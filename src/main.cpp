// Compiler driver, LLVM verification, and source diagnostics.

#include "emit.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <llvm/AsmParser/Parser.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/Verifier.h>
#include <llvm/Support/SourceMgr.h>

namespace {

void report_error(std::string_view path, std::string_view src, const sill::Error &err) {
  // Convert byte offsets to line and column only on the error path.
  std::size_t pos = std::min(err.token.pos, src.size());
  std::size_t line = 1;
  std::size_t line_start = 0;
  for (std::size_t i = 0; i < pos; ++i) {
    if (src[i] == '\n') {
      ++line;
      line_start = i + 1;
    }
  }
  std::size_t line_end = src.find('\n', line_start);
  if (line_end == std::string_view::npos)
    line_end = src.size();

  std::size_t col = pos - line_start;
  std::cerr << path << ":" << line << ":" << col + 1 << ": " << err.message << "\n"
            << src.substr(line_start, line_end - line_start) << "\n"
            << std::string(col, ' ') << "^\n";
}

} // namespace

int main(int argc, char **argv) {
  if (argc != 2) {
    std::cerr << "usage: sillc file.sl > file.ll\n";
    return 2;
  }

  std::ifstream in(argv[1]);
  if (!in) {
    std::cerr << "cannot read " << argv[1] << "\n";
    return 2;
  }

  std::string src((std::istreambuf_iterator<char>(in)), {});
  try {
    // Build the full tree, resolve its types and permissions, then lower it to IR.
    sill::Program prog = sill::Parser(sill::lex(src)).parse();
    sill::Checker(prog).run();
    std::string ir = sill::Emitter(prog).run();

    // Malformed IR here indicates a compiler bug. Source errors should already
    // have been reported by the front end.
    llvm::LLVMContext ctx;
    llvm::SMDiagnostic diag;
    auto mod = llvm::parseAssemblyString(ir, diag, ctx);
    if (!mod) {
      diag.print("internal IR error", llvm::errs());
      return 3;
    }
    if (llvm::verifyModule(*mod, &llvm::errs()))
      return 3;
    mod->print(llvm::outs(), nullptr);
  } catch (const sill::Error &err) {
    report_error(argv[1], src, err);
    return 1;
  }
}
