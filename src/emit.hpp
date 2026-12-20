// Lowering the checked syntax tree to LLVM IR.

#pragma once

#include "check.hpp"
#include <sstream>

namespace sill {

class Emitter {
public:
  explicit Emitter(const Program &prog) : prog_(prog) {}

  std::string run() {
    emit_records();
    for (const auto &[name, fn] : prog_.funcs)
      emit_function(name, fn);
    return out_.str();
  }

private:
  const Program &prog_;
  std::ostringstream out_{};
  std::ostringstream alloc_{};
  std::ostringstream body_{};
  int serial_ = 0;

  // All pointer modes share one ABI representation. Only register accesses
  // need special instructions in the IR.
  static std::string llvm_type(std::string_view t) {
    if (is_ptr(t))
      return "ptr";
    if (int bits = int_bits(t))
      return "i" + std::to_string(bits);
    if (t == "bool")
      return "i1";
    return "%" + std::string(t);
  }

  static std::string_view binary_op(std::string_view op, bool is_unsigned) {
    if (op == "+")
      return "add";
    if (op == "-")
      return "sub";
    if (op == "*")
      return "mul";
    if (op == "&")
      return "and";
    if (op == "|")
      return "or";
    if (op == "^")
      return "xor";
    if (op == "<<")
      return "shl";
    if (op == ">>")
      return is_unsigned ? "lshr" : "ashr";
    if (op == "<")
      return is_unsigned ? "icmp ult" : "icmp slt";
    if (op == "<=")
      return is_unsigned ? "icmp ule" : "icmp sle";
    if (op == ">")
      return is_unsigned ? "icmp ugt" : "icmp sgt";
    if (op == ">=")
      return is_unsigned ? "icmp uge" : "icmp sge";
    if (op == "==")
      return "icmp eq";
    return "icmp ne";
  }

  std::string fresh() { return "v" + std::to_string(serial_++); }

  static std::string slot_name(int id) { return "%s" + std::to_string(id); }

  std::string emit_inst(std::string_view rhs) {
    std::string reg = "%" + fresh();
    body_ << "  " << reg << " = " << rhs << "\n";
    return reg;
  }

  void emit_store(std::string_view type, std::string_view val, std::string_view addr,
                  bool is_volatile = false) {
    body_ << "  store " << (is_volatile ? "volatile " : "") << llvm_type(type) << " "
          << val << ", ptr " << addr << "\n";
  }

  // Hoist storage to the entry block so loops reuse one slot and LLVM can
  // promote eligible locals to SSA. Initialization stays at the declaration.
  void emit_local(int id, std::string_view type, std::string_view val) {
    std::string addr = slot_name(id);
    alloc_ << "  " << addr << " = alloca " << llvm_type(type) << "\n";
    emit_store(type, val, addr);
  }

  void emit_jump(std::string_view label) { body_ << "  br label %" << label << "\n"; }

  void emit_label(std::string_view label) { body_ << label << ":\n"; }

  // Compute the address for assignment or & without reading the object.
  std::string emit_place(const Node &n) {
    if (n.kind == NodeKind::Name)
      return slot_name(n.slot);
    const Node &base = n.kids[0];
    if (n.kind == NodeKind::Field) {
      return emit_inst("getelementptr " + llvm_type(base.type) + ", ptr " +
                       emit_place(base) + ", i32 0, i32 " + std::to_string(n.slot));
    }
    return emit_value(base);
  }

  // Produce an SSA operand. For a storage location, load its contents.
  std::string emit_value(const Node &n) {
    const std::string &tok = n.at.text;
    std::string ty = llvm_type(n.type);

    switch (n.kind) {
    case NodeKind::Num:
      return std::to_string(n.num);

    case NodeKind::Call: {
      bool is_record = prog_.records.count(tok) > 0;
      if (is_record) {
        std::string agg = "poison";
        for (std::size_t i = 0; i < n.kids.size(); ++i) {
          std::string arg = llvm_type(n.kids[i].type) + " " + emit_value(n.kids[i]);
          agg = emit_inst("insertvalue " + ty + " " + agg + ", " + arg + ", " +
                          std::to_string(i));
        }
        return agg;
      }
      std::string args;
      for (std::size_t i = 0; i < n.kids.size(); ++i) {
        if (i > 0)
          args += ", ";
        args += llvm_type(n.kids[i].type) + " " + emit_value(n.kids[i]);
      }
      return emit_inst("call " + ty + " @" + tok + "(" + args + ")");
    }

    case NodeKind::Unary:
      if (tok == "&")
        return emit_place(n.kids[0]);
      if (tok == "-")
        return emit_inst("sub " + ty + " 0, " + emit_value(n.kids[0]));
      if (tok == "~")
        return emit_inst("xor " + ty + " " + emit_value(n.kids[0]) + ", -1");
      break; // '*' falls through to load below.

    case NodeKind::Binary: {
      // Sill arithmetic wraps. LLVM no-wrap flags would require proof that
      // overflow is impossible.
      std::string lhs = emit_value(n.kids[0]);
      std::string rhs = emit_value(n.kids[1]);
      bool is_unsigned = n.kids[0].type.starts_with("u");
      if (tok == "<<" || tok == ">>") {
        int bits = int_bits(n.kids[0].type);
        if ((bits & (bits - 1)) == 0)
          rhs = emit_inst("and " + ty + " " + rhs + ", " + std::to_string(bits - 1));
        else
          rhs = emit_inst("urem " + ty + " " + rhs + ", " + std::to_string(bits));
      }

      return emit_inst(std::string(binary_op(tok, is_unsigned)) + " " +
                       llvm_type(n.kids[0].type) + " " + lhs + ", " + rhs);
    }

    case NodeKind::Cast: {
      std::string val = emit_value(n.kids[0]);
      std::string from_ty = llvm_type(n.kids[0].type);
      int from_bits = int_bits(n.kids[0].type);
      int to_bits = int_bits(n.type);
      if (from_bits == to_bits)
        return val;
      std::string op = to_bits < from_bits
                           ? "trunc"
                           : (n.kids[0].type.starts_with("u") ? "zext" : "sext");
      return emit_inst(op + " " + from_ty + " " + val + " to " + ty);
    }

    case NodeKind::Slice: {
      std::string val = emit_value(n.kids[0]);
      std::string from_ty = llvm_type(n.kids[0].type);
      auto lo = n.kids.back().num;

      if (lo != 0)
        val = emit_inst("lshr " + from_ty + " " + val + ", " + std::to_string(lo));

      if (from_ty == ty)
        return val;

      return emit_inst("trunc " + from_ty + " " + val + " to " + ty);
    }

    case NodeKind::Concat: {
      std::string result;
      for (const auto &kid : n.kids) {
        std::string val = emit_value(kid);
        std::string from_ty = llvm_type(kid.type);
        int width = int_bits(kid.type);

        val = emit_inst("zext " + from_ty + " " + val + " to " + ty);

        if (result.empty()) {
          result = val;
          continue;
        }

        result = emit_inst("shl " + ty + " " + result + ", " + std::to_string(width));
        result = emit_inst("or " + ty + " " + result + ", " + val);
      }
      return result;
    }

    default:
      break;
    }

    // Reading the pointer itself is ordinary. Reading the register through it
    // is volatile because even an unused sample may change device state.
    bool is_volatile = (n.access == Access::Rx && !is_ptr(n.type));
    return emit_inst(std::string(is_volatile ? "load volatile " : "load ") + ty +
                     ", ptr " + emit_place(n));
  }

  // A true result means control cannot fall through. The caller must avoid
  // adding a branch after an existing terminator.
  bool emit_block(const Node &blk) {
    for (const auto &stmt : blk.kids) {
      const Node &first = stmt.kids[0];

      switch (stmt.kind) {
      case NodeKind::While: {
        std::string head = fresh();
        std::string yes = fresh();
        std::string no = fresh();
        emit_jump(head);
        emit_label(head);
        std::string cond = emit_value(first);
        body_ << "  br i1 " << cond << ", label %" << yes << ", label %" << no << "\n";
        emit_label(yes);
        if (!emit_block(stmt.kids[1]))
          emit_jump(head);
        emit_label(no);
        break;
      }

      case NodeKind::If: {
        std::string yes = fresh();
        std::string no = fresh();
        std::string end = fresh();
        std::string cond = emit_value(first);
        body_ << "  br i1 " << cond << ", label %" << yes << ", label %" << no << "\n";
        emit_label(yes);
        bool then_term = emit_block(stmt.kids[1]);
        if (!then_term)
          emit_jump(end);
        emit_label(no);
        bool else_term = (stmt.kids.size() == 3) && emit_block(stmt.kids[2]);
        if (!else_term)
          emit_jump(end);
        if (then_term && else_term)
          return true;
        emit_label(end);
        break;
      }

      case NodeKind::Assign: {
        std::string addr = emit_place(first);
        std::string val = emit_value(stmt.kids[1]);
        // Keep each device write observable. Volatile supplies no synchronization.
        emit_store(first.type, val, addr, first.access == Access::Tx);
        break;
      }

      case NodeKind::Return: {
        std::string val = emit_value(first);
        body_ << "  ret " << llvm_type(first.type) << " " << val << "\n";
        return true;
      }

      case NodeKind::Let:
      case NodeKind::Var:
        emit_local(stmt.slot, first.type, emit_value(first));
        break;

      case NodeKind::Discard:
        emit_value(first);
        break;

      default:
        break;
      }
    }
    return false;
  }

  void emit_records() {
    for (const auto &[name, rec] : prog_.records) {
      out_ << "%" << name << " = type { ";
      for (std::size_t i = 0; i < rec.fields.size(); ++i) {
        if (i > 0)
          out_ << ", ";
        out_ << llvm_type(rec.fields[i].type);
      }
      out_ << " }\n";
    }
  }

  void emit_function(const std::string &name, const Function &fn) {
    alloc_.str("");
    alloc_.clear();
    body_.str("");
    body_.clear();
    serial_ = 0;

    out_ << (fn.external ? "declare " : "define ") << llvm_type(fn.result) << " @"
         << name << "(";

    // Callers may pass the same address to read and edit parameters.
    // Adding noalias here would let LLVM assume otherwise.
    for (std::size_t i = 0; i < fn.args.size(); ++i) {
      std::string arg_reg = "%a" + std::to_string(i);
      if (i > 0)
        out_ << ", ";
      out_ << llvm_type(fn.args[i].type) << " " << arg_reg;
      if (!fn.external)
        emit_local(static_cast<int>(i), fn.args[i].type, arg_reg);
    }

    if (fn.external) {
      out_ << ")\n";
      return;
    }

    emit_block(fn.body);
    out_ << ") {\nentry:\n" << alloc_.str() << body_.str() << "}\n";
  }
};

} // namespace sill
