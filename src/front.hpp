// Tokenization, syntax tree representation, and recursive-descent parsing.

#pragma once

#include <cctype>
#include <charconv>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sill {

struct Token {
  std::string text;
  std::size_t pos = 0;
};

struct Error {
  Token token;
  std::string message;
};

[[noreturn]] inline void fail(Token token, std::string message) {
  throw Error{std::move(token), std::move(message)};
}

inline int int_bits(std::string_view t) {
  if (t.size() < 2 || (t[0] != 'i' && t[0] != 'u') || t[1] == '0')
    return 0;
  int bits = 0;
  const char *end = t.data() + t.size();
  auto res = std::from_chars(t.data() + 1, end, bits);
  if (res.ec != std::errc() || res.ptr != end || bits < 1 || bits > 64)
    return 0;
  return bits;
}

inline bool is_int(std::string_view t) { return int_bits(t) > 0; }

enum class Access {
  None,
  Read,
  Edit,
  Rx,
  Tx,
};

inline Access parse_access(std::string_view s) {
  if (s == "read")
    return Access::Read;
  if (s == "edit")
    return Access::Edit;
  if (s == "rx")
    return Access::Rx;
  if (s == "tx")
    return Access::Tx;
  return Access::None;
}

enum class NodeKind {
  Name,
  Num,
  Call,
  Field,
  Unary,
  Binary,
  Cast,
  Slice,
  Concat,
  Block,
  If,
  While,
  Return,
  Let,
  Var,
  Assign,
  Discard,
  Extern,
};

// Preserve source offsets on every token so later compiler stages
// can report diagnostics against the original source.
inline std::vector<Token> lex(std::string_view src) {
  constexpr std::string_view kPunct = "(){}[]:;,+-*&|^~.=<>!";
  constexpr std::string_view kCmpEq = "=<>!";

  std::vector<Token> tokens;
  for (std::size_t i = 0; i < src.size();) {
    std::size_t start = i;
    auto c = static_cast<unsigned char>(src[i++]);
    if (std::isspace(c))
      continue;
    if (src.substr(start, 2) == "//") {
      while (i < src.size() && src[i] != '\n')
        ++i;
      continue;
    }
    if (std::isalnum(c) || c == '_') {
      while (i < src.size() &&
             (std::isalnum(static_cast<unsigned char>(src[i])) || src[i] == '_')) {
        ++i;
      }
    } else if (kPunct.find(static_cast<char>(c)) == std::string_view::npos) {
      fail({std::string(src.substr(start, 1)), start}, "invalid character");
    } else if (i < src.size() && (c == '<' || c == '>') && src[i] == c) {
      ++i;
    } else if (i < src.size() && src[i] == '=' &&
               kCmpEq.find(static_cast<char>(c)) != std::string_view::npos) {
      ++i;
    }
    tokens.push_back({std::string(src.substr(start, i - start)), start});
  }
  tokens.push_back({"<end>", src.size()});
  return tokens;
}

// The parser constructs the syntax tree.
// Semantic analysis fills in type, access permission, and slot ID.
// Code generation consumes the fully checked tree.
struct Node {
  Token at;
  NodeKind kind;
  std::vector<Node> kids{};
  std::string type{};
  Access access = Access::None;
  int slot = -1; // Local storage ID or field index, depending on the node.
  std::uint64_t num = 0;
};

struct Field {
  Token name;
  std::string type;
  Access mode = Access::None;
};

using Fields = std::vector<Field>;

struct Record {
  Token name;
  Fields fields;
};

struct Function {
  Token name;
  Fields args;
  std::string result;
  bool external = false;
  Node body;
};

struct Program {
  std::map<std::string, Record> records;
  std::map<std::string, Function> funcs;
};

class Parser {
public:
  explicit Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

  // Collect all declarations before semantic analysis.
  // This allows forward references and mutually recursive functions.
  Program parse() {
    Program prog;
    while (peek().text != "<end>") {
      bool is_record = eat("record");
      bool is_extern = !is_record && eat("extern");
      if (!is_record)
        need("fn");

      Token name = parse_ident();
      if (prog.records.count(name.text) || prog.funcs.count(name.text) ||
          is_int(name.text)) {
        fail(name, "duplicate or builtin");
      }

      if (is_record) {
        need("{");
        prog.records.emplace(name.text, Record{name, parse_fields("}", false)});
        continue;
      }

      need("(");
      Fields args = parse_fields(")", true);
      need(":");
      std::string result = parse_type();
      if (is_extern)
        need(";");
      Node body = is_extern ? Node{name, NodeKind::Extern} : parse_block();
      prog.funcs.emplace(name.text, Function{name, std::move(args), std::move(result),
                                             is_extern, std::move(body)});
    }
    return prog;
  }

private:
  std::vector<Token> tokens_;
  std::size_t pos_ = 0;

  static bool is_keyword(std::string_view s) {
    constexpr std::string_view kKeywords =
        " fn extern record if else while return let var read edit rx tx as ";
    std::string padded;
    padded.reserve(s.size() + 2);
    padded.push_back(' ');
    padded.append(s);
    padded.push_back(' ');
    return kKeywords.find(padded) != std::string_view::npos;
  }

  static int precedence(std::string_view op) {
    if (op == "==" || op == "!=")
      return 1;
    if (op == "<" || op == "<=" || op == ">" || op == ">=")
      return 2;
    if (op == "|")
      return 3;
    if (op == "^")
      return 4;
    if (op == "&")
      return 5;
    if (op == "<<" || op == ">>")
      return 6;
    if (op == "+" || op == "-")
      return 7;
    if (op == "*")
      return 8;
    return 0;
  }

  const Token &peek() const { return tokens_.at(pos_); }

  bool eat(std::string_view s) {
    if (peek().text != s)
      return false;
    ++pos_;
    return true;
  }

  Token take() {
    Token t = peek();
    if (t.text == "<end>")
      fail(t, "unexpected end");
    ++pos_;
    return t;
  }

  void need(std::string_view s) {
    if (!eat(s))
      fail(peek(), "expected '" + std::string(s) + "'");
  }

  Token parse_ident() {
    Token t = take();
    auto first = static_cast<unsigned char>(t.text[0]);
    if (!std::isalpha(first) && first != '_')
      fail(t, "expected name");
    if (is_keyword(t.text))
      fail(t, "reserved name");
    return t;
  }

  std::string parse_type() {
    bool is_ptr = eat("*");
    return (is_ptr ? "*" : "") + parse_ident().text;
  }

  Fields parse_fields(std::string_view end, bool allow_modes) {
    Fields fields;
    if (eat(end))
      return fields;

    do {
      Token name = parse_ident();
      need(":");
      Access mode = Access::None;
      if (allow_modes) {
        if (Access parsed = parse_access(peek().text); parsed != Access::None) {
          take();
          mode = parsed;
        }
      }
      for (const auto &existing : fields) {
        if (existing.name.text == name.text)
          fail(name, "duplicate name");
      }
      fields.push_back({std::move(name), parse_type(), mode});
    } while (eat(","));
    need(end);
    return fields;
  }

  Node parse_primary() {
    Token t = peek();
    if (eat("(")) {
      Node inner = parse_expr();
      need(")");
      return inner;
    }
    if (eat("{")) {
      Node node{t, NodeKind::Concat};
      node.kids.push_back(parse_expr());
      need(",");
      do {
        node.kids.push_back(parse_expr());
      } while (eat(","));
      need("}");
      return node;
    }
    if (eat("-") || eat("*") || eat("&") || eat("~"))
      return Node{t, NodeKind::Unary, {parse_expr(9)}};
    if (std::isdigit(static_cast<unsigned char>(t.text[0]))) {
      take();
      return Node{t, NodeKind::Num};
    }

    Node node{parse_ident(), NodeKind::Name};
    if (eat("(")) {
      node.kind = NodeKind::Call;
      if (!eat(")")) {
        do {
          node.kids.push_back(parse_expr());
        } while (eat(","));
        need(")");
      }
    }
    return node;
  }

  // Precedence climbing parser.
  // Increasing the minimum precedence for the right operand
  // makes binary operators left-associative.
  Node parse_expr(int min_prec = 1) {
    Node lhs = parse_primary();
    for (;;) {
      if (eat("."))
        lhs = Node{parse_ident(), NodeKind::Field, {std::move(lhs)}};
      else if (eat("as"))
        lhs = Node{parse_ident(), NodeKind::Cast, {std::move(lhs)}};
      else if (peek().text == "[") {
        Token t = take();
        Node slice{t, NodeKind::Slice, {std::move(lhs)}};
        slice.kids.push_back(parse_expr());
        if (eat(":"))
          slice.kids.push_back(parse_expr());
        need("]");
        lhs = std::move(slice);
      } else
        break;
    }

    for (;;) {
      int prec = precedence(peek().text);
      if (prec == 0 || prec < min_prec)
        return lhs;
      Token op = take();
      Node rhs = parse_expr(prec + 1);
      lhs = Node{std::move(op), NodeKind::Binary, {std::move(lhs), std::move(rhs)}};
    }
  }

  Node parse_stmt() {
    Token t = peek();
    if (eat("while")) {
      Node cond = parse_expr();
      Node body = parse_block();
      return Node{t, NodeKind::While, {std::move(cond), std::move(body)}};
    }
    if (eat("if")) {
      Node stmt{t, NodeKind::If, {parse_expr(), parse_block()}};
      if (eat("else"))
        stmt.kids.push_back(parse_block());
      return stmt;
    }

    Node stmt{t, NodeKind::Discard};
    if (eat("return")) {
      stmt.kind = NodeKind::Return;
      stmt.kids.push_back(parse_expr());
    } else if (eat("let") || eat("var")) {
      stmt.kind = (t.text == "let") ? NodeKind::Let : NodeKind::Var;
      stmt.at = parse_ident();
      need("=");
      stmt.kids.push_back(parse_expr());
    } else {
      stmt.kids.push_back(parse_expr());
      if (eat("=")) {
        stmt.kind = NodeKind::Assign;
        stmt.kids.push_back(parse_expr());
      }
    }
    need(";");
    return stmt;
  }

  Node parse_block() {
    Node blk{peek(), NodeKind::Block};
    need("{");
    while (!eat("}"))
      blk.kids.push_back(parse_stmt());
    return blk;
  }
};

} // namespace sill
