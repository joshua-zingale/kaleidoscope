#include <iostream>
#include <map>
#include <memory>
#include <stdlib.h>
#include <string>
#include <vector>

enum Token {
  tok_eof = -1,
  tok_def = -2,
  tok_extern = -3,
  tok_identifier = -4,
  tok_number = -5,
};

static void print_token_name(int tok) {
  switch (tok) {
  default:
    puts("Unknown token");
    break;
  case tok_eof:
    puts("EOF");
    break;
  case tok_def:
    puts("def");
    break;
  case tok_extern:
    puts("extern");
    break;
  case tok_identifier:
    puts("ident");
    break;
  case tok_number:
    puts("num");
    break;
  }
}

static std::string IdentifierStr;
static double NumVal;

static int gettok() {
  static int LastChar = ' ';

  while (isspace(LastChar))
    LastChar = getchar();

  if (isalpha(LastChar)) {
    IdentifierStr = LastChar;
    while (isalnum((LastChar = getchar())))
      IdentifierStr += LastChar;

    if (IdentifierStr == "def")
      return tok_def;
    if (IdentifierStr == "extern")
      return tok_extern;
    return tok_identifier;
  }
  if (isdigit(LastChar) || LastChar == '.') {
    std::string NumStr;
    do {
      NumStr += LastChar;
      LastChar = getchar();
    } while (isdigit(LastChar) || LastChar == '.');
    NumVal = strtod(NumStr.c_str(), 0);
    return tok_number;
  }
  if (LastChar == '#') {
    do
      LastChar = getchar();
    while (LastChar != EOF && LastChar != '\n' && LastChar != '\r');
    if (LastChar != EOF)
      return gettok();
  }
  if (LastChar == EOF)
    return tok_eof;

  int ThisChar = LastChar;
  LastChar = getchar();
  return ThisChar;
}

#define AST_NODE_LIST(V)                                                       \
  V(NumberExprAST) V(VariableExprAST) V(BinaryExprAST) V(CallExprAST)

#define FORWARD(N) class N;
AST_NODE_LIST(FORWARD)

class ExprVisitor {
public:
  virtual ~ExprVisitor() = default;
#define VISIT_FUNC(N) virtual void visit(N &node) = 0;
  AST_NODE_LIST(VISIT_FUNC)
};

#define ENABLE_VISITOR                                                         \
  void accept(ExprVisitor &v) override { v.visit(*this); }

class ExprAST {
public:
  virtual ~ExprAST() = default;
  virtual void accept(ExprVisitor &v) = 0;
};

class NumberExprAST : public ExprAST {

public:
  double Val;
  NumberExprAST(double Val) : Val(Val) {}
  ENABLE_VISITOR
};

class VariableExprAST : public ExprAST {
public:
  std::string Name;
  VariableExprAST(const std::string &Name) : Name(Name) {}
  ENABLE_VISITOR
};

class BinaryExprAST : public ExprAST {
public:
  char Op;
  std::unique_ptr<ExprAST> LHS, RHS;
  BinaryExprAST(char Op, std::unique_ptr<ExprAST> LHS,
                std::unique_ptr<ExprAST> RHS)
      : Op(Op), LHS(std::move(LHS)), RHS(std::move(RHS)) {}
  ENABLE_VISITOR
};

class CallExprAST : public ExprAST {
public:
  std::string Callee;
  std::vector<std::unique_ptr<ExprAST>> Args;
  CallExprAST(const std::string &Callee,
              std::vector<std::unique_ptr<ExprAST>> Args)
      : Callee(Callee), Args(std::move(Args)) {}
  ENABLE_VISITOR
};

class PrettyPrintExprVisitor : public ExprVisitor {

public:
  std::ostream &Out;
  PrettyPrintExprVisitor(std::ostream &S) : Out(S) {}

  void visit(NumberExprAST &n) override { Out << n.Val; }
  void visit(VariableExprAST &n) override { Out << n.Name; }
  void visit(BinaryExprAST &n) override {
    Out << '(';
    n.LHS->accept(*this);
    Out << ' ' << n.Op << ' ';
    n.RHS->accept(*this);
    Out << ')';
  }
  void visit(CallExprAST &n) override {
    Out << n.Callee << '(';
    bool first = true;
    for (auto &arg : n.Args) {
      if (!first)
        Out << ", ";
      arg->accept(*this);
      first = false;
    }
    Out << ')';
  }
};

class PrototypeAST {
public:
  std::string Name;
  std::vector<std::string> Args;
  PrototypeAST(const std::string &Name, std::vector<std::string> Args)
      : Name(Name), Args(std::move(Args)) {}
  const std::string &getName() const { return Name; }
};

class FunctionAST {

public:
  std::unique_ptr<PrototypeAST> Proto;
  std::unique_ptr<ExprAST> Body;
  FunctionAST(std::unique_ptr<PrototypeAST> Proto,
              std::unique_ptr<ExprAST> Body)
      : Proto(std::move(Proto)), Body(std::move(Body)) {}
};

static int CurTok;
static int getNextToken() { return CurTok = gettok(); }

std::unique_ptr<ExprAST> LogError(const char *Str) {
  fprintf(stderr, "Error: %s\n", Str);
  return nullptr;
}
std::unique_ptr<PrototypeAST> LogErrorP(const char *Str) {
  LogError(Str);
  return nullptr;
}

static std::unique_ptr<ExprAST> ParseExpression();

static std::unique_ptr<ExprAST> ParseNumberExpr() {
  auto Result = std::make_unique<NumberExprAST>(NumVal);
  getNextToken();
  return std::move(Result);
}

static std::unique_ptr<ExprAST> ParseParenExpr() {
  getNextToken();
  auto V = ParseExpression();
  if (!V)
    return nullptr;
  if (CurTok != ')')
    return LogError("expected ')'");
  getNextToken();
  return V;
}

static std::unique_ptr<ExprAST> ParseIdentifierExpr() {
  std::string IdName = IdentifierStr;

  getNextToken();

  if (CurTok != '(')
    return std::make_unique<VariableExprAST>(IdName);

  // Eat the '('
  getNextToken();
  std::vector<std::unique_ptr<ExprAST>> Args;
  if (CurTok != ')') {
    while (true) {
      if (auto Arg = ParseExpression())
        Args.push_back(std::move(Arg));
      else
        return nullptr;
      if (CurTok == ')')
        break;

      if (CurTok != ',')
        return LogError("Expected ')' or ',' in argument list");

      // Eat the ','
      getNextToken();
    }
  }

  // Eat the ')'
  getNextToken();

  return std::make_unique<CallExprAST>(IdName, std::move(Args));
}

static std::unique_ptr<ExprAST> ParsePrimary() {
  switch (CurTok) {
  default:
    return LogError("unknown token when expecting an expression");
  case tok_identifier:
    return ParseIdentifierExpr();
  case tok_number:
    return ParseNumberExpr();
  case '(':
    return ParseParenExpr();
  }
}

static int GetTokPrecedence() {
  switch (CurTok) {
  default:
    return -1;
  case '>':
    return 10;
  case '+':
  case '-':
    return 20;
  case '*':
  case '/':
    return 40;
  }
}

static std::unique_ptr<ExprAST> ParseBinOpRHS(int ExprPrec,
                                              std::unique_ptr<ExprAST> LHS) {

  while (true) {
    int TokPrec = GetTokPrecedence();

    if (TokPrec < ExprPrec)
      return LHS;

    int BinOp = CurTok;
    getNextToken();

    auto RHS = ParsePrimary();
    if (!RHS)
      return nullptr;

    int NextPrec = GetTokPrecedence();
    if (TokPrec < NextPrec) {
      RHS = ParseBinOpRHS(TokPrec + 1, std::move(RHS));
      if (!RHS)
        return nullptr;
    }

    LHS =
        std::make_unique<BinaryExprAST>(BinOp, std::move(LHS), std::move(RHS));
  }
}

static std::unique_ptr<PrototypeAST> ParsePrototype() {
  if (CurTok != tok_identifier)
    return LogErrorP("Expected function name in prototype");

  std::string FnName = IdentifierStr;
  getNextToken();
  if (CurTok != '(')
    return LogErrorP("Expected '(' in prototype");

  std::vector<std::string> ArgNames;
  while (getNextToken() == tok_identifier)
    ArgNames.push_back(IdentifierStr);
  if (CurTok != ')')
    return LogErrorP("Expected ')' in prototype");

  getNextToken();

  return std::make_unique<PrototypeAST>(FnName, std::move(ArgNames));
}

static std::unique_ptr<FunctionAST> ParseDefinition() {
  getNextToken();
  auto Proto = ParsePrototype();
  if (!Proto)
    return nullptr;

  if (auto E = ParseExpression())
    return std::make_unique<FunctionAST>(std::move(Proto), std::move(E));
  return nullptr;
}

static std::unique_ptr<PrototypeAST> ParseExtern() {
  getNextToken();
  return ParsePrototype();
}

static std::unique_ptr<FunctionAST> ParseTopLevelExpr() {
  if (auto E = ParseExpression()) {
    auto Proto =
        std::make_unique<PrototypeAST>("__anon__", std::vector<std::string>());
    return std::make_unique<FunctionAST>(std::move(Proto), std::move(E));
  }
  return nullptr;
}

static std::unique_ptr<ExprAST> ParseExpression() {
  auto LHS = ParsePrimary();
  if (!LHS)
    return nullptr;
  return ParseBinOpRHS(0, std::move(LHS));
}

static void MainLoop() {
  while (true) {
    fprintf(stderr, "ready> ");
    switch (CurTok) {
    case tok_eof:
      return;
    case ';':
      getNextToken();
      break;
    case tok_def:
      if (ParseDefinition() != nullptr)
        fprintf(stderr, "Parsed a function definition.\n");
      else
        getNextToken();
      break;
    case tok_extern:
      if (ParseExtern() != nullptr)
        fprintf(stderr, "Parsed an extern\n");
      else
        getNextToken();
      break;
    default:
      auto expr = ParseTopLevelExpr();
      if (expr != nullptr)
        fprintf(stderr, "Parsed a top-level expression.\n");
      else
        getNextToken();
      break;
    }
  }
}

int PrettyPrint() {
  getNextToken();
  auto Result = ParseExpression();
  if (!Result)
    return 1;
  auto pp = PrettyPrintExprVisitor(std::cout);
  Result->accept(pp);
  return 0;
}

int main() {

  fprintf(stderr, "ready> ");
  getNextToken();
  MainLoop();
}
