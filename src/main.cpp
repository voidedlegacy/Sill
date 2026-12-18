#include "emit.hpp"
#include <fstream>
#include <iostream>
#include <llvm/AsmParser/Parser.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/Verifier.h>
#include <llvm/Support/SourceMgr.h>
int main(int argc, char **argv) {
  if (argc != 2) {
    cerr << "usage: sillc file.sl > file.ll\n";
    return 2;
  }
  ifstream in(argv[1]);
  if (!in) {
    cerr << "cannot read " << argv[1] << "\n";
    return 2;
  }
  string src((istreambuf_iterator<char>(in)), {});
  try {
    auto p = Parser{lex(src)}.parse();
    Checker{p}.run();
    auto ir = Emitter{p}.run();
    llvm::LLVMContext ctx;
    llvm::SMDiagnostic d;
    auto m = llvm::parseAssemblyString(ir, d, ctx);
    if (!m) {
      d.print("internal IR error", llvm::errs());
      return 3;
    }
    if (llvm::verifyModule(*m, &llvm::errs()))
      return 3;
    m->print(llvm::outs(), nullptr);
  } catch (const Error &e) {
    size_t line = 1, start = 0;
    for (size_t i = 0; i < e.t.pos; i++)
      if (src[i] == '\n') {
        ++line;
        start = i + 1;
      }
    cerr << argv[1] << ":" << line << ":" << e.t.pos - start + 1 << ": "
         << e.why << "\n"
         << src.substr(start, src.find('\n', start) - start) << "\n"
         << string(e.t.pos - start, ' ') << "^\n";
    return 1;
  }
}
