#pragma once
#include <cctype>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
using namespace std;
struct Token {
  string s;
  size_t pos;
};
struct Error {
  Token t;
  string why;
};
[[noreturn]] inline void fail(Token t, string msg) { throw Error{t, msg}; }
inline vector<Token> lex(const string &s) {
  vector<Token> v;
  for (size_t i = 0; i < s.size();) {
    size_t a = i;
    auto c = (unsigned char)s[i++];
    if (isspace(c))
      continue;
    if (s.compare(a, 2, "//") == 0) {
      while (i < s.size() && s[i] != '\n')
        ++i;
      continue;
    }
    if (isalnum(c) || c == '_') {
      while (i < s.size() && (isalnum((unsigned char)s[i]) || s[i] == '_'))
        ++i;
    } else if (string("(){}:;,+-*&.=<>!").find(c) == string::npos)
      fail({s.substr(a, 1), a}, "invalid character");
    else if (i < s.size() && s[i] == '=' &&
             string("=<>!").find(c) != string::npos)
      ++i;
    v.push_back({s.substr(a, i - a), a});
  }
  v.push_back({"<end>", s.size()});
  return v;
}
struct Node {
  Token at;
  string op;
  vector<Node> kids{};
  string type{}, root{};
  int slot = -1;
};
struct Field {
  Token name;
  string type;
  string mode = "";
};
struct Function {
  Token name;
  vector<Field> args;
  string result;
  bool external;
  Node body;
};
using Fields = vector<Field>;
struct Program {
  map<string, Fields> records;
  map<string, Function> funcs;
};
struct Parser {
  vector<Token> tokens;
  size_t i = 0;
  Token peek() { return tokens.at(i); }
  bool eat(string s) {
    if (peek().s != s)
      return false;
    ++i;
    return true;
  }
  Token take() {
    auto t = peek();
    if (t.s == "<end>")
      fail(t, "unexpected end");
    ++i;
    return t;
  }
  void need(string s) {
    if (!eat(s))
      fail(peek(), "expected '" + s + "'");
  }
  Token id() {
    auto t = take();
    if (!isalpha((unsigned char)t.s[0]) && t.s[0] != '_')
      fail(t, "expected name");
    if (string(
            " fn extern record if else while return let var read edit rx tx ")
            .find(" " + t.s + " ") != string::npos)
      fail(t, "reserved name");
    return t;
  }
  string type() {
    bool ptr = eat("*");
    return (ptr ? "*" : "") + id().s;
  }
  Fields fields(string end, bool params) {
    Fields fs;
    if (!eat(end)) {
      do {
        auto n = id();
        need(":");
        string m;
        if (params && (peek().s == "read" || peek().s == "edit" ||
                       peek().s == "rx" || peek().s == "tx"))
          m = take().s;
        for (auto &f : fs)
          if (f.name.s == n.s)
            fail(n, "duplicate name");
        fs.push_back({n, type(), m});
      } while (eat(","));
      need(end);
    }
    return fs;
  }
  Node expr(int min = 1) {
    Token t = peek();
    Node x{t, "name"};
    if (eat("(")) {
      x = expr();
      need(")");
    } else if (eat("-") || eat("*") || eat("&"))
      x = {t, "unary", {expr(5)}};
    else if (isdigit((unsigned char)t.s[0])) {
      take();
      x.op = "num";
    } else {
      id();
      if (eat("(")) {
        x.op = "call";
        if (!eat(")")) {
          do {
            x.kids.push_back(expr());
          } while (eat(","));
          need(")");
        }
      }
    }
    while (eat("."))
      x = {id(), "field", {x}};
    static const map<string, int> prec = {{"==", 1}, {"!=", 1}, {"<", 2},
                                          {"<=", 2}, {">", 2},  {">=", 2},
                                          {"+", 3},  {"-", 3},  {"*", 4}};
    for (;;) {
      auto p = prec.find(peek().s);
      if (p == prec.end() || p->second < min)
        return x;
      auto op = take();
      x = {op, "binary", {x, expr(p->second + 1)}};
    }
  }
  Node block() {
    Node b{peek(), "block"};
    need("{");
    while (!eat("}")) {
      auto t = peek();
      Node s{t, t.s};
      if (eat("while") || eat("if")) {
        s.kids.push_back(expr());
        s.kids.push_back(block());
        if (t.s == "if" && eat("else"))
          s.kids.push_back(block());
      } else {
        if (eat("return"))
          s.kids.push_back(expr());
        else if (eat("let") || eat("var")) {
          s.at = id();
          need("=");
          s.kids.push_back(expr());
        } else {
          s.kids.push_back(expr());
          if (eat("=")) {
            s.op = "assign";
            s.kids.push_back(expr());
          } else
            s.op = "discard";
        }
        need(";");
      }
      b.kids.push_back(std::move(s));
    }
    return b;
  }
  Program parse() {
    Program p;
    while (peek().s != "<end>") {
      bool rec = eat("record"), ext = !rec && eat("extern");
      if (!rec)
        need("fn");
      auto n = id();
      if (p.records.count(n.s) || p.funcs.count(n.s) || n.s == "i32" ||
          n.s == "i64")
        fail(n, "duplicate or builtin");
      if (rec) {
        need("{");
        p.records[n.s] = fields("}", false);
        continue;
      }
      need("(");
      auto a = fields(")", true);
      need(":");
      auto r = type();
      if (ext)
        need(";");
      p.funcs.emplace(
          n.s, Function{n, a, r, ext, ext ? Node{n, "extern"} : block()});
    }
    return p;
  }
};
