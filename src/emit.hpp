#pragma once
#include "check.hpp"
#include <sstream>
struct Emitter {
  Program &p;
  ostringstream out{}, alloc{}, body{};
  int serial = 0;
  string ty(string t) {
    return ptr(t) ? "ptr" : integer(t) ? t : t == "bool" ? "i1" : "%" + t;
  }
  string fresh() { return "v" + to_string(serial++); }
  string slot(int i) { return "%s" + to_string(i); }
  string emit(string rhs) {
    auto v = "%" + fresh();
    body << "  " << v << " = " << rhs << "\n";
    return v;
  }
  void store(string t, string v, string addr) {
    body << "  store " << ty(t) << " " << v << ", ptr " << addr << "\n";
  }
  void local(int i, string t, string v) {
    alloc << "  " << slot(i) << " = alloca " << ty(t) << "\n";
    store(t, v, slot(i));
  }
  string place(Node &n) {
    if (n.op == "name")
      return slot(n.slot);
    auto &a = n.kids[0];
    if (n.op == "field")
      return emit("getelementptr " + ty(a.type) + ", ptr " + place(a) +
                  ", i32 0, i32 " + to_string(n.slot));
    return value(a);
  }
  string value(Node &n) {
    auto s = n.at.s, t = ty(n.type);
    auto &k = n.kids;
    if (n.op == "num") {
      if (s.back() == 'L')
        s.pop_back();
      return s;
    }
    if (n.op == "call") {
      string args = "", v = "poison";
      int i = 0;
      for (auto &x : k) {
        auto arg = ty(x.type) + " " + value(x);
        if (p.records.count(s))
          v = emit("insertvalue " + t + " " + v + ", " + arg + ", " +
                   to_string(i++));
        else
          args += (args.empty() ? "" : ", ") + arg;
      }
      return p.records.count(s)
                 ? v
                 : emit("call " + t + " @" + s + "(" + args + ")");
    }
    if (n.op == "unary" && s == "&")
      return place(k[0]);
    if (n.op == "unary" && s == "-")
      return emit("sub " + t + " 0, " + value(k[0]));
    if (n.op == "binary") {
      static const map<string, string> ops = {
          {"+", "add"},       {"-", "sub"},       {"*", "mul"},
          {"<", "icmp slt"},  {"<=", "icmp sle"}, {">", "icmp sgt"},
          {">=", "icmp sge"}, {"==", "icmp eq"},  {"!=", "icmp ne"}};
      auto l = value(k[0]);
      auto r = value(k[1]);
      return emit(ops.at(s) + " " + ty(k[0].type) + " " + l + ", " + r);
    }
    return emit(
        string(n.root == "rx" && !ptr(n.type) ? "load volatile " : "load ") +
        t + ", ptr " + place(n));
  }
  void jump(string label) { body << "  br label %" << label << "\n"; }
  void label(string l) { body << l << ":\n"; }
  bool block(Node &b) {
    for (auto &n : b.kids) {
      auto &k = n.kids;
      auto &a = k[0];
      auto o = n.op;
      if (o == "if" || o == "while") {
        bool loop = o == "while";
        auto head = fresh(), yes = fresh(), no = fresh(), end = fresh();
        if (loop) {
          jump(head);
          label(head);
        }
        auto c = value(a);
        body << "  br i1 " << c << ", label %" << yes << ", label %" << no
             << "\n";
        label(yes);
        bool l = block(k[1]);
        if (!l)
          jump(loop ? head : end);
        label(no);
        if (loop)
          continue;
        bool r = k.size() == 3 && block(k[2]);
        if (!r)
          jump(end);
        if (r && l)
          return true;
        label(end);
      } else if (o == "assign") {
        auto addr = place(a);
        auto v = value(k[1]);
        if (a.root == "tx")
          body << "  store volatile i32 " << v << ", ptr " << addr << "\n";
        else
          store(a.type, v, addr);
      } else {
        auto v = value(a);
        if (o == "return") {
          body << "  ret " << ty(a.type) << " " << v << "\n";
          return true;
        }
        if (o != "discard")
          local(n.slot, a.type, v);
      }
    }
    return false;
  }
  string run() {
    for (auto &[name, fs] : p.records) {
      out << "%" << name << " = type { ";
      for (auto &f : fs)
        out << (&f == &fs.front() ? "" : ", ") << ty(f.type);
      out << " }\n";
    }
    for (auto &[name, f] : p.funcs) {
      alloc.str("");
      body.str("");
      serial = 0;
      out << (f.external ? "declare " : "define ") << ty(f.result) << " @"
          << name << "(";
      int i = 0;
      for (auto &a : f.args) {
        string v = "%a" + to_string(i);
        out << (i ? ", " : "") << ty(a.type) << " " << v;
        if (!f.external)
          local(i, a.type, v);
        ++i;
      }
      if (f.external) {
        out << ")\n";
        continue;
      }
      block(f.body);
      out << ") {\nentry:\n" << alloc.str() << body.str() << "}\n";
    }
    return out.str();
  }
};
