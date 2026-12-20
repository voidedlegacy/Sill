// Name resolution, type checking, and memory access permissions.

#pragma once

#include "front.hpp"
#include <charconv>
#include <cstdint>

namespace sill {

inline bool is_ptr(std::string_view t) { return t.starts_with("*"); }

// access records permission along this access path. Two bindings with different
// permissions can still refer to the same object.
struct Binding {
  std::string type;
  Access access = Access::None;
  int slot = -1;
};

class Checker {
public:
  explicit Checker(Program &prog) : prog_(prog) {}

  // Validate all record layouts and signatures before checking any function body.
  void run() {
    check_records();
    check_signatures();
    for (auto &[name, fn] : prog_.funcs) {
      if (fn.external)
        continue;
      env_.clear();
      next_slot_ = 0;
      result_type_ = fn.result;
      for (const auto &arg : fn.args) {
        Access mode = (arg.mode == Access::None) ? Access::Read : arg.mode;
        bind(arg.name, arg.type, mode);
      }
      require(fn.name, check_block(fn.body), "missing return");
    }
  }

private:
  Program &prog_;
  std::map<std::string, Binding> env_{};
  int next_slot_ = 0;
  std::string result_type_{};

  static void require(const Token &t, bool ok, std::string why) {
    if (!ok)
      fail(t, std::move(why));
  }

  static void expect_type(const Token &t, std::string_view got,
                          std::string_view expected) {
    require(t, got == expected,
            "expected " + std::string(expected) + ", got " + std::string(got));
  }

  static bool is_writable(Access access) {
    return access == Access::Edit || access == Access::Tx;
  }

  static bool can_pass_pointer(Access param_mode, Access arg_access) {
    // The only implicit conversion is edit -> read. Register modes must
    // match exactly so a helper cannot silently drop volatile access.
    return param_mode == arg_access ||
           (param_mode == Access::Read && arg_access == Access::Edit);
  }

  int bind(const Token &t, std::string type, Access access) {
    require(t, !env_.count(t.text), "duplicate binding");
    int slot = next_slot_++;
    env_[t.text] = {std::move(type), access, slot};
    return slot;
  }

  void check_records() const {
    for (const auto &[name, rec] : prog_.records) {
      if (name == "bool" || rec.fields.empty())
        fail(rec.name, "invalid record");
      for (const auto &field : rec.fields)
        require(field.name, is_int(field.type), "fields require integer types");
    }
  }

  void check_signatures() const {
    for (const auto &[name, fn] : prog_.funcs) {
      require(fn.name, is_int(fn.result), "result requires integer type");
      for (const auto &arg : fn.args) {
        if (arg.mode == Access::Rx || arg.mode == Access::Tx)
          expect_type(arg.name, arg.type, "*i32");

        bool valid = false;
        if (is_ptr(arg.type)) {
          std::string pointee = arg.type.substr(1);
          valid = arg.mode != Access::None &&
                  (is_int(pointee) || prog_.records.count(pointee));
        } else {
          valid = is_int(arg.type) && arg.mode == Access::None;
        }
        require(arg.name, valid, "expected integer or read/edit pointer");
      }
    }
  }

  // Check children first so each parent can use their resolved types and permissions.
  // Only the outermost assignment target gets is_destination=true. Computing its
  // address may still involve reads, which must obey the usual access rules.
  std::string check_expr(Node &n, bool is_destination = false) {
    for (auto &kid : n.kids)
      check_expr(kid);

    const Token &t = n.at;
    switch (n.kind) {
    case NodeKind::Name: {
      auto it = env_.find(t.text);
      if (it == env_.end())
        fail(t, "unknown variable");
      n.access = it->second.access;
      n.slot = it->second.slot;
      return n.type = it->second.type;
    }

    case NodeKind::Num: {
      std::string_view digits = t.text;
      std::string type;
      bool is_unsigned = false;
      int bits = 32;

      if (auto pos = digits.find_last_of("iu");
          pos != std::string_view::npos && int_bits(digits.substr(pos)) > 0) {
        std::string_view suf = digits.substr(pos);
        type = std::string(suf);
        is_unsigned = suf[0] == 'u';
        bits = int_bits(suf);
        digits.remove_suffix(suf.size());
      } else {
        bool wide = digits.ends_with('L');
        if (wide)
          digits.remove_suffix(1);
        is_unsigned = digits.ends_with('U');
        if (is_unsigned)
          digits.remove_suffix(1);
        bits = wide ? 64 : 32;
        type = (is_unsigned ? "u" : "i") + std::to_string(bits);
      }

      int base = 10;
      if (digits.starts_with("0x") || digits.starts_with("0X")) {
        base = 16;
        digits.remove_prefix(2);
      } else if (digits.starts_with("0b") || digits.starts_with("0B")) {
        base = 2;
        digits.remove_prefix(2);
      }

      std::uint64_t val = 0;
      const char *end = digits.data() + digits.size();
      auto res = std::from_chars(digits.data(), end, val, base);
      std::uint64_t limit =
          is_unsigned ? (bits == 64 ? UINT64_MAX : (std::uint64_t{1} << bits) - 1)
                      : (std::uint64_t{1} << (bits - 1)) - 1;

      require(t, res.ec == std::errc() && res.ptr == end && val <= limit,
              "invalid or oversized literal");
      n.num = val;
      return n.type = std::move(type);
    }

    case NodeKind::Call: {
      auto rec_it = prog_.records.find(t.text);
      auto fn_it = prog_.funcs.find(t.text);
      bool is_record = (rec_it != prog_.records.end());
      if (!is_record && fn_it == prog_.funcs.end())
        fail(t, "unknown function");

      const Fields &params = is_record ? rec_it->second.fields : fn_it->second.args;
      require(t, n.kids.size() == params.size(), "wrong argument count");
      for (std::size_t i = 0; i < n.kids.size(); ++i) {
        expect_type(n.kids[i].at, n.kids[i].type, params[i].type);
        if (is_ptr(n.kids[i].type)) {
          require(n.kids[i].at, can_pass_pointer(params[i].mode, n.kids[i].access),
                  "incompatible pointer permission");
        }
      }
      return n.type = is_record ? t.text : fn_it->second.result;
    }

    case NodeKind::Field: {
      const Node &base = n.kids[0];
      auto rec_it = prog_.records.find(base.type);
      require(t, rec_it != prog_.records.end() && base.access != Access::None,
              "field needs a record place");
      int index = 0;
      for (const auto &field : rec_it->second.fields) {
        if (field.name.text == t.text) {
          n.slot = index;
          n.access = base.access;
          return n.type = field.type;
        }
        ++index;
      }
      fail(t, "unknown field");
    }

    case NodeKind::Unary: {
      const Node &operand = n.kids[0];
      if (t.text == "*") {
        require(t, is_ptr(operand.type), "expected pointer");
        n.access = operand.access;
        require(t, is_destination || n.access != Access::Tx, "cannot read tx register");
        return n.type = operand.type.substr(1);
      }
      if (t.text == "&") {
        // Preserve the original permission through &*p and &record.field.
        require(t, !is_ptr(operand.type) && operand.access != Access::None,
                "expected addressable value");
        n.access = operand.access;
        return n.type = "*" + operand.type;
      }
      require(t, is_int(operand.type), "expected integer");
      return n.type = operand.type;
    }

    case NodeKind::Binary: {
      const std::string &lhs_type = n.kids[0].type;
      require(t, is_int(lhs_type), "expected integer");
      expect_type(t, n.kids[1].type, lhs_type);
      bool preserves_type = t.text == "+" || t.text == "-" || t.text == "*" ||
                            t.text == "&" || t.text == "|" || t.text == "^" ||
                            t.text == "<<" || t.text == ">>";

      return n.type = preserves_type ? lhs_type : "bool";
    }

    case NodeKind::Cast: {
      require(t, is_int(n.kids[0].type), "cast requires integer operand");
      require(t, is_int(t.text), "cast requires integer type");
      return n.type = t.text;
    }

    case NodeKind::Slice: {
      int bits = int_bits(n.kids[0].type);
      require(t, bits > 0, "slice requires integer operand");

      const auto &hi = n.kids[1];
      const auto &lo = n.kids.back();

      require(t, hi.kind == NodeKind::Num && lo.kind == NodeKind::Num,
              "slice bounds must be integer literals");
      require(t, hi.num >= lo.num, "reversed slice bounds");
      require(t, hi.num < static_cast<std::uint64_t>(bits), "slice out of bounds");

      return n.type = "u" + std::to_string(hi.num - lo.num + 1);
    }

    case NodeKind::Concat: {
      int bits = 0;
      for (const auto &kid : n.kids) {
        int width = int_bits(kid.type);
        require(kid.at, width > 0, "concat requires integer operands");
        bits += width;
        require(t, bits <= 64, "concat exceeds 64 bits");
      }
      return n.type = "u" + std::to_string(bits);
    }

    default:
      fail(t, "unexpected expression node");
    }
  }

  // Return true when every path through this block returns a value.
  bool check_block(Node &blk) {
    auto saved_env = env_;
    bool terminated = false;

    for (auto &stmt : blk.kids) {
      if (terminated)
        fail(stmt.at, "unreachable statement");

      Node &first = stmt.kids[0];
      std::string first_type = check_expr(first, stmt.kind == NodeKind::Assign);

      switch (stmt.kind) {
      case NodeKind::Return:
        expect_type(stmt.at, first_type, result_type_);
        terminated = true;
        break;

      case NodeKind::Let:
      case NodeKind::Var: {
        // An inner scope cannot save a local address in an outer pointer
        // binding. An immutable binding can still point to writable data.
        bool is_let = (stmt.kind == NodeKind::Let);
        require(stmt.at, is_let || !is_ptr(first_type),
                "pointer bindings must be immutable");
        Access access =
            is_ptr(first_type) ? first.access : (is_let ? Access::Read : Access::Edit);
        stmt.slot = bind(stmt.at, first_type, access);
        break;
      }

      case NodeKind::Assign:
        require(stmt.at, !is_ptr(first_type), "cannot rebind pointer");
        require(first.at, is_writable(first.access), "write requires edit access");
        expect_type(stmt.at, check_expr(stmt.kids[1]), first_type);
        break;

      case NodeKind::Discard:
        require(stmt.at, first.kind == NodeKind::Call, "expected call");
        break;

      case NodeKind::While:
        expect_type(stmt.at, first_type, "bool");
        check_block(stmt.kids[1]);
        break;

      case NodeKind::If: {
        expect_type(stmt.at, first_type, "bool");
        bool then_returns = check_block(stmt.kids[1]);
        if (stmt.kids.size() == 3) {
          bool else_returns = check_block(stmt.kids[2]);
          terminated = then_returns && else_returns;
        }
        break;
      }

      default:
        fail(stmt.at, "unexpected statement node");
      }
    }

    // Restore visible names, but keep allocating unique slots across sibling blocks.
    env_ = std::move(saved_env);
    return terminated;
  }
};

} // namespace sill
