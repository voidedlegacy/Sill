#pragma once
#include "front.hpp"
#include <charconv>
inline bool integer(string t) { return t == "i32" || t == "i64"; }
inline bool ptr(string t) { return t.starts_with("*"); }
struct Binding {
  string type, root;
  int slot;
};
struct Checker {
  Program &p;
  map<string, Binding> env{};
  int next = 0;
  string result{};
  void require(Token t, bool ok, string why) {
    if (!ok)
      fail(t, why);
  }
  void same(Token t, string a, string b) {
    require(t, a == b, "expected " + b + ", got " + a);
  }
  void bind(Token t, string type, string root) {
    require(t, !env.count(t.s), "duplicate binding");
    env[t.s] = {type, root, next++};
  }
  string check(Node &n, bool destination = false) {
    auto t = n.at;
    auto s = t.s;
    auto &k = n.kids;
    auto &o = n.op;
    for (auto &x : k)
      check(x);
    if (o == "name") {
      if (!env.count(s))
        fail(t, "unknown variable");
      auto b = env.at(s);
      n.root = b.root;
      n.slot = b.slot;
      return n.type = b.type;
    }
    if (o == "num") {
      bool wide = s.back() == 'L';
      if (wide)
        s.pop_back();
      uint64_t v;
      auto end = s.data() + s.size();
      auto r = from_chars(s.data(), end, v);
      require(t,
              r.ec == errc() && r.ptr == end &&
                  v <= (wide ? INT64_MAX : INT32_MAX),
              "invalid or oversized literal");
      return n.type = wide ? "i64" : "i32";
    }
    if (o == "call") {
      bool rec = p.records.count(s);
      if (!rec && !p.funcs.count(s))
        fail(t, "unknown function");
      auto &fs = rec ? p.records.at(s) : p.funcs.at(s).args;
      require(t, k.size() == fs.size(), "wrong argument count");
      for (size_t i = 0; i < k.size(); ++i) {
        same(k[i].at, k[i].type, fs[i].type);
        if (ptr(k[i].type)) {
          auto m = fs[i].mode, r = k[i].root;
          require(k[i].at, m == r || (m == "read" && r == "edit"),
                  "incompatible pointer permission");
        }
      }
      return n.type = rec ? s : p.funcs.at(s).result;
    }
    auto &a = k[0];
    auto u = a.type;
    if (o == "field") {
      require(t, p.records.count(u) && !a.root.empty(),
              "field needs a record place");
      int i = 0;
      for (auto &f : p.records.at(u)) {
        if (f.name.s == s) {
          n.slot = i;
          n.root = a.root;
          return n.type = f.type;
        }
        ++i;
      }
      fail(t, "unknown field");
    }
    if (o == "unary") {
      if (s == "*") {
        require(t, ptr(u), "expected pointer");
        n.root = a.root;
        require(t, destination || n.root != "tx", "cannot read tx register");
        return n.type = u.substr(1);
      }
      if (s == "&") {
        require(t, !ptr(u) && !a.root.empty(), "expected addressable value");
        n.root = a.root;
        return n.type = "*" + u;
      }
      require(t, integer(u), "expected integer");
      return n.type = u;
    }
    require(t, integer(u), "expected integer");
    same(t, k[1].type, u);
    return n.type = (s == "+" || s == "-" || s == "*") ? u : "bool";
  }
  void writable(Node &n) {
    require(n.at, n.root == "edit" || n.root == "tx",
            "write requires edit access");
  }
  bool block(Node &b) {
    auto saved = env;
    bool done = false;
    for (auto &n : b.kids) {
      if (done)
        fail(n.at, "unreachable statement");
      auto &k = n.kids;
      auto &a = k[0];
      auto o = n.op;
      auto u = check(a, o == "assign");
      if (o == "return") {
        same(n.at, u, result);
        done = true;
      } else if (o == "let" || o == "var") {
        require(n.at, o == "let" || !ptr(u),
                "pointer bindings must be immutable");
        n.slot = next;
        bind(n.at, u, ptr(u) ? a.root : o == "var" ? "edit" : "read");
      } else if (o == "assign") {
        require(n.at, !ptr(u), "cannot rebind pointer");
        writable(a);
        same(n.at, check(k[1]), u);
      } else if (o == "discard")
        require(n.at, a.op == "call", "expected call");
      else {
        same(n.at, u, "bool");
        bool left = block(k[1]);
        if (k.size() == 3)
          done = block(k[2]) && left;
      }
    }
    env = saved;
    return done;
  }
  void run() {
    for (auto &[name, fs] : p.records) {
      if (name == "bool" || fs.empty())
        fail({name, 0}, "invalid record");
      for (auto &f : fs)
        require(f.name, integer(f.type), "fields require integer types");
    }
    for (auto &[name, f] : p.funcs) {
      require(f.name, integer(f.result), "result requires integer type");
      for (auto &a : f.args) {
        auto u = a.type;
        if (a.mode == "rx" || a.mode == "tx")
          same(a.name, u, "*i32");
        require(a.name,
                ptr(u) ? (!a.mode.empty() && (integer(u.substr(1)) ||
                                              p.records.count(u.substr(1))))
                       : (integer(u) && a.mode.empty()),
                "expected integer or read/edit pointer");
      }
    }
    for (auto &[name, f] : p.funcs)
      if (!f.external) {
        env.clear();
        next = 0;
        result = f.result;
        for (auto &a : f.args)
          bind(a.name, a.type, a.mode.empty() ? "read" : a.mode);
        require(f.name, block(f.body), "missing return");
      }
  }
};
