#include "core/cardscript.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core/i18n.h"

namespace CardScript {

double Value::asNum() const {
  if (kind == NUM) return num;
  if (kind == BOOL) return flag ? 1.0 : 0.0;
  if (kind == STR) return strtod(str.c_str(), nullptr);
  return 0.0;
}

std::string Value::asStr() const {
  if (kind == STR) return str;
  if (kind == BOOL) return flag ? "true" : "false";
  if (kind == NIL) return "";
  if (kind == LIST) return "[list]";
  char buf[40];
  if (fabs(num - (double)(long long)num) < 1e-9 && fabs(num) < 1e14) {
    snprintf(buf, sizeof(buf), "%lld", (long long)num);
  } else {
    snprintf(buf, sizeof(buf), "%.4g", num);
  }
  return std::string(buf);
}

// ---------- Helpers de chaine ----------
static std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && isspace((unsigned char)s[a])) a++;
  while (b > a && isspace((unsigned char)s[b - 1])) b--;
  return s.substr(a, b - a);
}

static std::string stripComment(const std::string& line) {
  bool inStr = false;
  char q = 0;
  for (size_t i = 0; i < line.size(); i++) {
    char c = line[i];
    if (inStr) {
      if (c == '\\' && i + 1 < line.size()) { i++; continue; }
      if (c == q) inStr = false;
    } else {
      if (c == '"' || c == '\'') { inStr = true; q = c; }
      else if (c == '#') return line.substr(0, i);
      else if (c == '-' && i + 1 < line.size() && line[i + 1] == '-') return line.substr(0, i);
      else if (c == '/' && i + 1 < line.size() && line[i + 1] == '/') return line.substr(0, i);
    }
  }
  return line;
}

static bool startsWithWord(const std::string& s, const char* w) {
  size_t n = strlen(w);
  if (s.size() < n) return false;
  if (s.compare(0, n, w) != 0) return false;
  if (s.size() == n) return true;
  char next = s[n];
  return !(isalnum((unsigned char)next) || next == '_');
}

static bool endsWithWord(const std::string& s, const char* w) {
  size_t n = strlen(w);
  if (s.size() < n) return false;
  if (s.compare(s.size() - n, n, w) != 0) return false;
  if (s.size() == n) return true;
  char prev = s[s.size() - n - 1];
  return !(isalnum((unsigned char)prev) || prev == '_');
}

static std::vector<std::string> splitTopComma(const std::string& s) {
  std::vector<std::string> out;
  int paren = 0, brack = 0;
  bool inStr = false;
  char q = 0;
  size_t st = 0;
  for (size_t i = 0; i < s.size(); i++) {
    char c = s[i];
    if (inStr) {
      if (c == '\\' && i + 1 < s.size()) { i++; continue; }
      if (c == q) inStr = false;
    } else {
      if (c == '"' || c == '\'') { inStr = true; q = c; }
      else if (c == '(') paren++;
      else if (c == ')') paren--;
      else if (c == '[') brack++;
      else if (c == ']') brack--;
      else if (c == ',' && paren == 0 && brack == 0) {
        out.push_back(trim(s.substr(st, i - st)));
        st = i + 1;
      }
    }
  }
  std::string last = trim(s.substr(st));
  if (!last.empty() || !out.empty()) out.push_back(last);
  return out;
}

static bool isIdentChar(char c) {
  return isalnum((unsigned char)c) || c == '_';
}

static int findTopAssign(const std::string& s) {
  bool inStr = false;
  char q = 0;
  int paren = 0, brack = 0;
  for (size_t i = 0; i < s.size(); i++) {
    char c = s[i];
    if (inStr) {
      if (c == '\\' && i + 1 < s.size()) { i++; continue; }
      if (c == q) inStr = false;
    } else {
      if (c == '"' || c == '\'') { inStr = true; q = c; }
      else if (c == '(') paren++;
      else if (c == ')') paren--;
      else if (c == '[') brack++;
      else if (c == ']') brack--;
      else if (c == '=' && paren == 0 && brack == 0) {
        char prev = (i > 0) ? s[i - 1] : 0;
        char next = (i + 1 < s.size()) ? s[i + 1] : 0;
        if (prev == '=' || prev == '!' || prev == '<' || prev == '>' || next == '=') continue;
        return (int)i;
      }
    }
  }
  return -1;
}

static std::string toLower(const std::string& s) {
  std::string r = s;
  for (size_t i = 0; i < r.size(); i++) r[i] = (char)tolower((unsigned char)r[i]);
  return r;
}

// ---------- Moteur ----------
Engine::Engine() {}

void Engine::reset() {
  _stmts.clear();
  _funcs.clear();
  _globals.clear();
  _scopes.clear();
  _ops = 0;
  _callDepth = 0;
  _hasError = false;
  _errorLine = 0;
  _error.clear();
  _breaking = false;
  _returning = false;
  _retVal = Value::makeNil();
}

void Engine::fail(int line, const std::string& msg) {
  if (_hasError) return;
  _hasError = true;
  _errorLine = line;
  char buf[160];
  snprintf(buf, sizeof(buf), "L%d: %s", line, msg.c_str());
  _error = buf;
}

Value Engine::getVar(const std::string& name) const {
  if (!_scopes.empty()) {
    auto it = _scopes.back().locals.find(name);
    if (it != _scopes.back().locals.end()) return it->second;
  }
  auto g = _globals.find(name);
  if (g != _globals.end()) return g->second;
  return Value::makeNil();
}

void Engine::setVar(const std::string& name, const Value& v) {
  if (!_scopes.empty()) {
    // Met a jour la variable locale si elle existe, ou globale si elle existe deja en global
    auto loc = _scopes.back().locals.find(name);
    if (loc != _scopes.back().locals.end()) { loc->second = v; return; }
    auto glb = _globals.find(name);
    if (glb != _globals.end()) { glb->second = v; return; }
    _scopes.back().locals[name] = v;
    return;
  }
  _globals[name] = v;
}

Value Engine::getGlobal(const std::string& name) const {
  auto it = _globals.find(name);
  return (it != _globals.end()) ? it->second : Value::makeNil();
}

void Engine::setGlobal(const std::string& name, const Value& v) {
  _globals[name] = v;
}

bool Engine::compile(const std::string& source) {
  _stmts.clear();
  _funcs.clear();

  size_t pos = 0;
  int lineNo = 0;
  while (pos <= source.size()) {
    size_t nl = source.find('\n', pos);
    std::string raw = (nl == std::string::npos) ? source.substr(pos) : source.substr(pos, nl - pos);
    lineNo++;
    std::string s = trim(stripComment(raw));
    if (!s.empty()) {
      Stmt st;
      st.kind = Stmt::EMPTY;
      st.line = lineNo;
      st.jumpEnd = -1;
      st.jumpAlt = -1;

      if (s == "end") {
        st.kind = Stmt::END;
      } else if (s == "else") {
        st.kind = Stmt::ELSE;
      } else if (s == "break") {
        st.kind = Stmt::BREAK;
      } else if (startsWithWord(s, "return")) {
        st.kind = Stmt::RETURN;
        st.expr1 = trim(s.substr(6));
      } else if (startsWithWord(s, "if")) {
        std::string cond = trim(s.substr(2));
        if (endsWithWord(cond, "then")) cond = trim(cond.substr(0, cond.size() - 4));
        st.kind = Stmt::IF;
        st.expr1 = cond;
      } else if (startsWithWord(s, "elseif")) {
        std::string cond = trim(s.substr(6));
        if (endsWithWord(cond, "then")) cond = trim(cond.substr(0, cond.size() - 4));
        st.kind = Stmt::ELSEIF;
        st.expr1 = cond;
      } else if (startsWithWord(s, "while")) {
        std::string cond = trim(s.substr(5));
        if (endsWithWord(cond, "do")) cond = trim(cond.substr(0, cond.size() - 2));
        st.kind = Stmt::WHILE;
        st.expr1 = cond;
      } else if (startsWithWord(s, "for")) {
        std::string rest = trim(s.substr(3));
        if (endsWithWord(rest, "do")) rest = trim(rest.substr(0, rest.size() - 2));
        int eq = findTopAssign(rest);
        if (eq <= 0) { fail(lineNo, L3("Syntaxe for invalide", "Invalid for syntax", "Sintassi for non valida")); return false; }
        st.kind = Stmt::FOR;
        st.name = trim(rest.substr(0, eq));
        auto parts = splitTopComma(rest.substr(eq + 1));
        if (parts.size() < 2) { fail(lineNo, L3("for attend debut, fin", "for needs start, end", "for richiede inizio, fine")); return false; }
        st.expr1 = parts[0];
        st.expr2 = parts[1];
        st.expr3 = (parts.size() >= 3) ? parts[2] : "1";
      } else if (startsWithWord(s, "function")) {
        std::string rest = trim(s.substr(8));
        size_t lp = rest.find('(');
        size_t rp = rest.rfind(')');
        if (lp == std::string::npos || rp == std::string::npos || rp < lp) {
          fail(lineNo, L3("Syntaxe function invalide", "Invalid function syntax", "Sintassi function non valida"));
          return false;
        }
        st.kind = Stmt::FUNC;
        st.name = trim(rest.substr(0, lp));
        std::string pstr = trim(rest.substr(lp + 1, rp - lp - 1));
        if (!pstr.empty()) st.params = splitTopComma(pstr);
      } else {
        int eq = findTopAssign(s);
        if (eq > 0) {
          std::string lhs = trim(s.substr(0, eq));
          std::string rhs = trim(s.substr(eq + 1));
          size_t lb = lhs.find('[');
          if (lb != std::string::npos && lhs[lhs.size() - 1] == ']') {
            st.kind = Stmt::IDX_ASSIGN;
            st.name = trim(lhs.substr(0, lb));
            st.expr1 = trim(lhs.substr(lb + 1, lhs.size() - lb - 2));
            st.expr2 = rhs;
          } else {
            st.kind = Stmt::ASSIGN;
            st.name = lhs;
            st.expr1 = rhs;
          }
        } else {
          st.kind = Stmt::EXPR;
          st.expr1 = s;
        }
      }
      _stmts.push_back(st);
    }
    if (nl == std::string::npos) break;
    pos = nl + 1;
  }

  // Resolution des blocs IF/ELSEIF/ELSE/WHILE/FOR/FUNC -> END
  std::vector<int> stack;
  std::vector<int> branchChain;
  for (int i = 0; i < (int)_stmts.size(); i++) {
    Stmt::Kind k = _stmts[i].kind;
    if (k == Stmt::IF || k == Stmt::WHILE || k == Stmt::FOR || k == Stmt::FUNC) {
      stack.push_back(i);
      if (k == Stmt::IF) branchChain.push_back(i);
    } else if (k == Stmt::ELSEIF || k == Stmt::ELSE) {
      if (stack.empty() || (_stmts[stack.back()].kind != Stmt::IF)) {
        fail(_stmts[i].line, L3("else/elseif sans if", "else/elseif without if", "else/elseif senza if"));
        return false;
      }
      if (!branchChain.empty()) {
        _stmts[branchChain.back()].jumpAlt = i;
        branchChain.back() = i;
      }
    } else if (k == Stmt::END) {
      if (stack.empty()) {
        fail(_stmts[i].line, L3("end inattendu", "Unexpected end", "end inatteso"));
        return false;
      }
      int openIdx = stack.back();
      stack.pop_back();
      _stmts[openIdx].jumpEnd = i;
      if (_stmts[openIdx].kind == Stmt::IF) {
        if (!branchChain.empty()) {
          int lastBr = branchChain.back();
          branchChain.pop_back();
          if (_stmts[lastBr].jumpAlt < 0) _stmts[lastBr].jumpAlt = i;
        }
        // Lie les elseif/else internes vers jumpEnd
        for (int j = openIdx + 1; j < i; j++) {
          if (_stmts[j].kind == Stmt::ELSEIF || _stmts[j].kind == Stmt::ELSE) {
            if (_stmts[j].jumpEnd < 0) _stmts[j].jumpEnd = i;
          }
        }
      } else if (_stmts[openIdx].kind == Stmt::FUNC) {
        FuncDef fd;
        fd.bodyStart = openIdx + 1;
        fd.bodyEnd = i;
        fd.params = _stmts[openIdx].params;
        _funcs[_stmts[openIdx].name] = fd;
      }
    }
  }
  if (!stack.empty()) {
    fail(_stmts[stack.back()].line, L3("Bloc non ferme (end manquant)", "Unclosed block (missing end)", "Blocco aperto (end mancante)"));
    return false;
  }
  return true;
}

bool Engine::load(const std::string& source, ScriptHost* host) {
  reset();
  _host = host;
  if (!compile(source)) return false;
  _ops = 0;
  execRange(0, (int)_stmts.size());
  if (!_hasError && hasHook("on_start")) {
    callHook("on_start");
  }
  return !_hasError;
}

bool Engine::hasHook(const char* name) const {
  return _funcs.find(name) != _funcs.end();
}

bool Engine::callHook(const char* name) {
  if (_hasError) return false;
  auto it = _funcs.find(name);
  if (it == _funcs.end()) return true;
  _ops = 0;
  _breaking = false;
  _returning = false;
  _scopes.push_back(Scope());
  execRange(it->second.bodyStart, it->second.bodyEnd);
  _scopes.pop_back();
  _returning = false;
  return !_hasError;
}

bool Engine::execRange(int start, int end) {
  for (int i = start; i < end; ) {
    if (_hasError || _breaking || _returning) return !_hasError;
    if (++_ops > _opLimit) {
      fail(_stmts[i].line, L3("Watchdog: boucle trop longue", "Watchdog: loop too long", "Watchdog: ciclo troppo lungo"));
      return false;
    }
    const Stmt& st = _stmts[i];
    switch (st.kind) {
      case Stmt::FUNC:
        i = st.jumpEnd + 1;
        break;
      case Stmt::ASSIGN: {
        Value v = evalExpr(st.expr1, st.line);
        if (!_hasError) setVar(st.name, v);
        i++;
        break;
      }
      case Stmt::IDX_ASSIGN: {
        Value idxV = evalExpr(st.expr1, st.line);
        Value val = evalExpr(st.expr2, st.line);
        if (!_hasError) {
          Value arr = getVar(st.name);
          int idx = (int)idxV.asNum();
          if (arr.kind == Value::LIST && idx >= 0 && idx < 256) {
            if (idx >= (int)arr.list.size()) arr.list.resize((size_t)idx + 1);
            arr.list[(size_t)idx] = val;
            setVar(st.name, arr);
          } else {
            fail(st.line, L3("Index hors limites", "Index out of bounds", "Indice fuori limiti"));
          }
        }
        i++;
        break;
      }
      case Stmt::EXPR:
        evalExpr(st.expr1, st.line);
        i++;
        break;
      case Stmt::RETURN:
        _retVal = st.expr1.empty() ? Value::makeNil() : evalExpr(st.expr1, st.line);
        _returning = true;
        return !_hasError;
      case Stmt::BREAK:
        _breaking = true;
        return true;
      case Stmt::IF: {
        int cur = i;
        int endIdx = st.jumpEnd;
        while (cur < endIdx) {
          const Stmt& br = _stmts[cur];
          int nextBr = (br.jumpAlt >= 0 && br.jumpAlt <= endIdx) ? br.jumpAlt : endIdx;
          if (br.kind == Stmt::ELSE) {
            execRange(cur + 1, endIdx);
            break;
          }
          Value cv = evalExpr(br.expr1, br.line);
          if (_hasError) return false;
          if (cv.truthy()) {
            execRange(cur + 1, nextBr);
            break;
          }
          cur = nextBr;
        }
        i = endIdx + 1;
        break;
      }
      case Stmt::WHILE: {
        while (!_hasError) {
          if (++_ops > _opLimit) { fail(st.line, L3("Watchdog: boucle while", "Watchdog: while loop", "Watchdog: ciclo while")); return false; }
          Value cv = evalExpr(st.expr1, st.line);
          if (_hasError || !cv.truthy()) break;
          execRange(i + 1, st.jumpEnd);
          if (_breaking) { _breaking = false; break; }
          if (_returning) return true;
        }
        i = st.jumpEnd + 1;
        break;
      }
      case Stmt::FOR: {
        double a = evalExpr(st.expr1, st.line).asNum();
        double b = evalExpr(st.expr2, st.line).asNum();
        double step = evalExpr(st.expr3, st.line).asNum();
        if (step == 0.0) { fail(st.line, L3("Pas for = 0", "for step = 0", "Passo for = 0")); return false; }
        for (double v = a; (step > 0) ? (v <= b) : (v >= b); v += step) {
          if (++_ops > _opLimit) { fail(st.line, L3("Watchdog: boucle for", "Watchdog: for loop", "Watchdog: ciclo for")); return false; }
          setVar(st.name, Value::makeNum(v));
          execRange(i + 1, st.jumpEnd);
          if (_hasError) return false;
          if (_breaking) { _breaking = false; break; }
          if (_returning) return true;
        }
        i = st.jumpEnd + 1;
        break;
      }
      default:
        i++;
        break;
    }
  }
  return !_hasError;
}

// ---------- Evaluateur d'expressions ----------
struct ExprParser {
  Engine* eng;
  const std::string& s;
  int line;
  size_t i;

  ExprParser(Engine* e, const std::string& str, int ln) : eng(e), s(str), line(ln), i(0) {}

  void skip() { while (i < s.size() && isspace((unsigned char)s[i])) i++; }

  bool matchWord(const char* w) {
    skip();
    size_t n = strlen(w);
    if (s.size() - i < n) return false;
    if (s.compare(i, n, w) != 0) return false;
    if (i + n < s.size() && isIdentChar(s[i + n])) return false;
    i += n;
    return true;
  }

  bool matchOp(const char* op) {
    skip();
    size_t n = strlen(op);
    if (s.size() - i < n) return false;
    if (s.compare(i, n, op) != 0) return false;
    i += n;
    return true;
  }

  Value parseOr() {
    Value v = parseAnd();
    while (matchWord("or") || matchOp("||")) {
      Value r = parseAnd();
      v = Value::makeBool(v.truthy() || r.truthy());
    }
    return v;
  }

  Value parseAnd() {
    Value v = parseCmp();
    while (matchWord("and") || matchOp("&&")) {
      Value r = parseCmp();
      v = Value::makeBool(v.truthy() && r.truthy());
    }
    return v;
  }

  Value parseCmp() {
    Value v = parseAdd();
    while (true) {
      if (matchOp("==")) {
        Value r = parseAdd();
        bool eq = (v.kind == Value::STR || r.kind == Value::STR)
                    ? (v.asStr() == r.asStr())
                    : (v.kind == Value::BOOL && r.kind == Value::BOOL)
                        ? (v.flag == r.flag)
                        : (fabs(v.asNum() - r.asNum()) < 1e-9);
        v = Value::makeBool(eq);
      } else if (matchOp("!=") || matchOp("~=")) {
        Value r = parseAdd();
        bool eq = (v.kind == Value::STR || r.kind == Value::STR)
                    ? (v.asStr() == r.asStr())
                    : (fabs(v.asNum() - r.asNum()) < 1e-9);
        v = Value::makeBool(!eq);
      } else if (matchOp("<=")) { v = Value::makeBool(v.asNum() <= parseAdd().asNum()); }
      else if (matchOp(">=")) { v = Value::makeBool(v.asNum() >= parseAdd().asNum()); }
      else if (matchOp("<"))  { v = Value::makeBool(v.asNum() <  parseAdd().asNum()); }
      else if (matchOp(">"))  { v = Value::makeBool(v.asNum() >  parseAdd().asNum()); }
      else break;
    }
    return v;
  }

  Value parseAdd() {
    Value v = parseMul();
    while (true) {
      if (matchOp("+")) {
        Value r = parseMul();
        if (v.kind == Value::STR || r.kind == Value::STR) v = Value::makeStr(v.asStr() + r.asStr());
        else v = Value::makeNum(v.asNum() + r.asNum());
      } else if (matchOp("-")) {
        v = Value::makeNum(v.asNum() - parseMul().asNum());
      } else break;
    }
    return v;
  }

  Value parseMul() {
    Value v = parseUnary();
    while (true) {
      if (matchOp("*")) v = Value::makeNum(v.asNum() * parseUnary().asNum());
      else if (matchOp("/")) {
        double d = parseUnary().asNum();
        v = Value::makeNum(d == 0.0 ? 0.0 : (v.asNum() / d));
      } else if (matchOp("%")) {
        double d = parseUnary().asNum();
        v = Value::makeNum(d == 0.0 ? 0.0 : fmod(v.asNum(), d));
      } else break;
    }
    return v;
  }

  Value parseUnary() {
    if (matchWord("not") || matchOp("!")) return Value::makeBool(!parseUnary().truthy());
    if (matchOp("-")) return Value::makeNum(-parseUnary().asNum());
    if (matchOp("+")) return parseUnary();
    return parsePrimary();
  }

  Value parsePrimary();
};

Value Engine::evalExpr(const std::string& expr, int line) {
  if (_hasError) return Value::makeNil();
  ExprParser p(this, expr, line);
  Value v = p.parseOr();
  p.skip();
  if (p.i < expr.size() && !_hasError) {
    fail(line, L3("Expression invalide", "Invalid expression", "Espressione non valida"));
  }
  return v;
}

Value ExprParser::parsePrimary() {
  skip();
  if (i >= s.size()) return Value::makeNil();

  // Parentheses
  if (s[i] == '(') {
    i++;
    Value v = parseOr();
    skip();
    if (i < s.size() && s[i] == ')') i++;
    return v;
  }

  // Liste [a, b, c]
  if (s[i] == '[') {
    i++;
    Value lst = Value::makeList();
    while (i < s.size()) {
      skip();
      if (i < s.size() && s[i] == ']') { i++; break; }
      lst.list.push_back(parseOr());
      skip();
      if (i < s.size() && s[i] == ',') i++;
    }
    return lst;
  }

  // Chaine "..." ou '...'
  if (s[i] == '"' || s[i] == '\'') {
    char q = s[i++];
    std::string out;
    while (i < s.size()) {
      char c = s[i++];
      if (c == q) break;
      if (c == '\\' && i < s.size()) {
        char e = s[i++];
        if (e == 'n') out += '\n';
        else if (e == 't') out += '\t';
        else out += e;
      } else out += c;
    }
    return Value::makeStr(out);
  }

  // Nombre
  if (isdigit((unsigned char)s[i]) || (s[i] == '.' && i + 1 < s.size() && isdigit((unsigned char)s[i + 1]))) {
    size_t st = i;
    while (i < s.size() && (isdigit((unsigned char)s[i]) || s[i] == '.')) i++;
    return Value::makeNum(strtod(s.substr(st, i - st).c_str(), nullptr));
  }

  // Identifiant, appel de fonction ou indexation
  if (isalpha((unsigned char)s[i]) || s[i] == '_') {
    size_t st = i;
    while (i < s.size() && isIdentChar(s[i])) i++;
    std::string id = s.substr(st, i - st);
    if (id == "true") return Value::makeBool(true);
    if (id == "false") return Value::makeBool(false);
    if (id == "nil") return Value::makeNil();

    skip();
    Value v;
    if (i < s.size() && s[i] == '(') {
      i++;
      std::vector<Value> args;
      while (i < s.size()) {
        skip();
        if (i < s.size() && s[i] == ')') { i++; break; }
        args.push_back(parseOr());
        skip();
        if (i < s.size() && s[i] == ',') i++;
      }
      v = eng->callFunc(id, args, line);
    } else {
      v = eng->readVar(id);
    }
    if (i < s.size() && s[i] == '[') {
      i++;
      int idx = (int)parseOr().asNum();
      skip();
      if (i < s.size() && s[i] == ']') i++;
      if (v.kind == Value::LIST && idx >= 0 && idx < (int)v.list.size()) return v.list[(size_t)idx];
      if (v.kind == Value::STR && idx >= 0 && idx < (int)v.str.size()) return Value::makeStr(v.str.substr((size_t)idx, 1));
      return Value::makeNil();
    }
    return v;
  }

  return Value::makeNil();
}

static Value argAt(const std::vector<Value>& a, size_t idx) {
  return (idx < a.size()) ? a[idx] : Value::makeNil();
}
static std::string argStr(const std::vector<Value>& a, size_t idx, const char* def = "") {
  return (idx < a.size()) ? a[idx].asStr() : std::string(def);
}

Value Engine::callFunc(const std::string& name, const std::vector<Value>& args, int line) {
  if (_hasError) return Value::makeNil();
  // Fonctions utilisateur
  auto uf = _funcs.find(name);
  if (uf != _funcs.end()) {
    if (_callDepth >= 16) { fail(line, L3("Recursion trop profonde", "Recursion too deep", "Ricorsione troppo profonda")); return Value::makeNil(); }
    _callDepth++;
    Scope sc;
    for (size_t i = 0; i < uf->second.params.size(); i++) {
      sc.locals[uf->second.params[i]] = argAt(args, i);
    }
    _scopes.push_back(sc);
    _returning = false;
    _retVal = Value::makeNil();
    execRange(uf->second.bodyStart, uf->second.bodyEnd);
    Value rv = _retVal;
    _returning = false;
    _scopes.pop_back();
    _callDepth--;
    return rv;
  }

  // Helpers purs (math / chaines / listes)
  if (name == "abs") return Value::makeNum(fabs(argAt(args, 0).asNum()));
  if (name == "floor") return Value::makeNum(floor(argAt(args, 0).asNum()));
  if (name == "ceil") return Value::makeNum(ceil(argAt(args, 0).asNum()));
  if (name == "round") return Value::makeNum(round(argAt(args, 0).asNum()));
  if (name == "sqrt") { double x = argAt(args, 0).asNum(); return Value::makeNum(x < 0 ? 0 : sqrt(x)); }
  if (name == "sin") return Value::makeNum(sin(argAt(args, 0).asNum()));
  if (name == "cos") return Value::makeNum(cos(argAt(args, 0).asNum()));
  if (name == "min") return Value::makeNum(argAt(args, 0).asNum() < argAt(args, 1).asNum() ? argAt(args, 0).asNum() : argAt(args, 1).asNum());
  if (name == "max") return Value::makeNum(argAt(args, 0).asNum() > argAt(args, 1).asNum() ? argAt(args, 0).asNum() : argAt(args, 1).asNum());
  if (name == "str") return Value::makeStr(argAt(args, 0).asStr());
  if (name == "num") return Value::makeNum(argAt(args, 0).asNum());
  if (name == "upper") {
    std::string s = argStr(args, 0);
    for (size_t i = 0; i < s.size(); i++) s[i] = (char)toupper((unsigned char)s[i]);
    return Value::makeStr(s);
  }
  if (name == "lower") return Value::makeStr(toLower(argStr(args, 0)));
  if (name == "len") {
    Value v = argAt(args, 0);
    if (v.kind == Value::STR) return Value::makeNum((double)v.str.size());
    if (v.kind == Value::LIST) return Value::makeNum((double)v.list.size());
    return Value::makeNum(0);
  }
  if (name == "sub") {
    std::string s = argStr(args, 0);
    int st = (int)argAt(args, 1).asNum();
    int ln = args.size() >= 3 ? (int)argAt(args, 2).asNum() : (int)s.size();
    if (st < 0) st = 0;
    if (st >= (int)s.size() || ln <= 0) return Value::makeStr("");
    return Value::makeStr(s.substr((size_t)st, (size_t)ln));
  }
  if (name == "contains") {
    return Value::makeBool(argStr(args, 0).find(argStr(args, 1)) != std::string::npos);
  }

  if (!_host) return Value::makeNil();

  // API Ecran
  if (name == "clear") { _host->clear(argStr(args, 0, "bg")); return Value::makeNil(); }
  if (name == "width") return Value::makeNum(_host->width());
  if (name == "height") return Value::makeNum(_host->height());
  if (name == "rect") {
    _host->rect((int)argAt(args, 0).asNum(), (int)argAt(args, 1).asNum(),
                (int)argAt(args, 2).asNum(), (int)argAt(args, 3).asNum(), argStr(args, 4, "primary"));
    return Value::makeNil();
  }
  if (name == "fill_rect") {
    _host->fillRect((int)argAt(args, 0).asNum(), (int)argAt(args, 1).asNum(),
                    (int)argAt(args, 2).asNum(), (int)argAt(args, 3).asNum(), argStr(args, 4, "primary"));
    return Value::makeNil();
  }
  if (name == "round_rect") {
    _host->roundRect((int)argAt(args, 0).asNum(), (int)argAt(args, 1).asNum(),
                     (int)argAt(args, 2).asNum(), (int)argAt(args, 3).asNum(),
                     (int)argAt(args, 4).asNum(), argStr(args, 5, "primary"));
    return Value::makeNil();
  }
  if (name == "circle") {
    _host->circle((int)argAt(args, 0).asNum(), (int)argAt(args, 1).asNum(),
                  (int)argAt(args, 2).asNum(), argStr(args, 3, "primary"));
    return Value::makeNil();
  }
  if (name == "fill_circle") {
    _host->fillCircle((int)argAt(args, 0).asNum(), (int)argAt(args, 1).asNum(),
                      (int)argAt(args, 2).asNum(), argStr(args, 3, "primary"));
    return Value::makeNil();
  }
  if (name == "line") {
    _host->line((int)argAt(args, 0).asNum(), (int)argAt(args, 1).asNum(),
                (int)argAt(args, 2).asNum(), (int)argAt(args, 3).asNum(), argStr(args, 4, "text"));
    return Value::makeNil();
  }
  if (name == "tri") {
    _host->tri((int)argAt(args, 0).asNum(), (int)argAt(args, 1).asNum(),
               (int)argAt(args, 2).asNum(), (int)argAt(args, 3).asNum(),
               (int)argAt(args, 4).asNum(), (int)argAt(args, 5).asNum(), argStr(args, 6, "danger"));
    return Value::makeNil();
  }
  if (name == "card") {
    _host->card((int)argAt(args, 0).asNum(), (int)argAt(args, 1).asNum(),
                (int)argAt(args, 2).asNum(), (int)argAt(args, 3).asNum(), argStr(args, 4, "surface"));
    return Value::makeNil();
  }
  if (name == "bar") {
    _host->bar((int)argAt(args, 0).asNum(), (int)argAt(args, 1).asNum(),
               (int)argAt(args, 2).asNum(), (int)argAt(args, 3).asNum(),
               argAt(args, 4).asNum(), argStr(args, 5, "primary"));
    return Value::makeNil();
  }
  if (name == "text") {
    _host->text((int)argAt(args, 0).asNum(), (int)argAt(args, 1).asNum(),
                argStr(args, 2), argStr(args, 3, "text"),
                argStr(args, 4, "left"), args.size() >= 6 ? (int)argAt(args, 5).asNum() : 1);
    return Value::makeNil();
  }
  if (name == "text_w") return Value::makeNum(_host->textW(argStr(args, 0)));

  // API Entrees
  if (name == "up" || name == "down" || name == "left" || name == "right" ||
      name == "ok" || name == "back" || name == "space" || name == "tab" || name == "del") {
    return Value::makeBool(_host->inputFlag(name));
  }
  if (name == "pressed") return Value::makeBool(_host->keyPressed(argStr(args, 0)));
  if (name == "held") return Value::makeBool(_host->keyHeld(argStr(args, 0)));
  if (name == "chars") return Value::makeStr(_host->chars());
  if (name == "dt") return Value::makeNum(_host->dt());

  // API Audio
  if (name == "beep") { _host->beep((int)argAt(args, 0).asNum(), args.size() >= 2 ? (int)argAt(args, 1).asNum() : 40); return Value::makeNil(); }
  if (name == "tone") { _host->tone((int)argAt(args, 0).asNum(), args.size() >= 2 ? (int)argAt(args, 1).asNum() : 50); return Value::makeNil(); }
  if (name == "click") { _host->click(); return Value::makeNil(); }
  if (name == "notify") { _host->notify(); return Value::makeNil(); }
  if (name == "err") { _host->errSound(); return Value::makeNil(); }

  // API Stockage prive bac-a-sable
  if (name == "read") return Value::makeStr(_host->readData(argStr(args, 0)));
  if (name == "write") return Value::makeBool(_host->writeData(argStr(args, 0), argStr(args, 1)));
  if (name == "exists") return Value::makeBool(_host->existsData(argStr(args, 0)));

  // API Systeme
  if (name == "toast") { _host->toast(argStr(args, 0)); return Value::makeNil(); }
  if (name == "time_str") return Value::makeStr(_host->timeStr());
  if (name == "date_str") return Value::makeStr(_host->dateStr());
  if (name == "battery") return Value::makeNum(_host->battery());
  if (name == "millis") return Value::makeNum((double)_host->millis());
  if (name == "rand") return Value::makeNum(_host->randRange((int)argAt(args, 0).asNum(), (int)argAt(args, 1).asNum()));
  if (name == "exit") { _host->requestExit(); return Value::makeNil(); }

  // API Reseau (verifie par permissions dans ScriptHost)
  if (name == "wifi_ok") return Value::makeBool(_host->wifiOk());
  if (name == "http_get") return Value::makeStr(_host->httpGet(argStr(args, 0)));
  if (name == "i2c_scan") return Value::makeStr(_host->i2cScan());
  if (name == "i2c_read") return Value::makeNum(_host->i2cRead((int)argAt(args, 0).asNum(), (int)argAt(args, 1).asNum()));
  if (name == "i2c_write") return Value::makeBool(_host->i2cWrite((int)argAt(args, 0).asNum(), (int)argAt(args, 1).asNum(), (int)argAt(args, 2).asNum()));
  if (name == "pin_mode") { _host->pinModeSafe((int)argAt(args, 0).asNum(), (int)argAt(args, 1).asNum()); return Value::makeNil(); }
  if (name == "digital_read") return Value::makeNum(_host->digitalReadSafe((int)argAt(args, 0).asNum()));
  if (name == "digital_write") { _host->digitalWriteSafe((int)argAt(args, 0).asNum(), (int)argAt(args, 1).asNum()); return Value::makeNil(); }
  if (name == "pwm_write") { _host->pwmWriteSafe((int)argAt(args, 0).asNum(), (int)argAt(args, 1).asNum()); return Value::makeNil(); }

  fail(line, std::string(L3("Fonction inconnue: ", "Unknown function: ", "Funzione sconosciuta: ")) + name);
  return Value::makeNil();
}

} // namespace CardScript
