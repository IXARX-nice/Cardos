#pragma once
#include <stdint.h>
#include <string>
#include <vector>
#include <map>

// =============================================================================
// CardOS ADV — Moteur de script bac-a-sable CardScript (pure C++11, sans PSRAM)
// Syntaxe lisible inspiree Lua/Python :
//   x = 0
//   function on_update()
//     if ok() then x = x + 1 end
//   end
//   function on_draw()
//     clear()
//     text(120, 60, str(x), "primary", "center", 2)
//   end
// Garde-fou watchdog anti-boucle infinie + rapport d'erreur exact (ligne + msg).
// =============================================================================

namespace CardScript {

struct Value {
  enum Kind { NIL = 0, NUM, BOOL, STR, LIST };
  Kind kind;
  double num;
  bool flag;
  std::string str;
  std::vector<Value> list;

  Value() : kind(NIL), num(0.0), flag(false) {}
  static Value makeNil() { return Value(); }
  static Value makeNum(double v) { Value r; r.kind = NUM; r.num = v; return r; }
  static Value makeBool(bool b) { Value r; r.kind = BOOL; r.flag = b; return r; }
  static Value makeStr(const std::string& s) { Value r; r.kind = STR; r.str = s; return r; }
  static Value makeList() { Value r; r.kind = LIST; return r; }

  bool truthy() const {
    if (kind == NIL) return false;
    if (kind == BOOL) return flag;
    if (kind == NUM) return num != 0.0;
    if (kind == STR) return !str.empty();
    return !list.empty();
  }
  double asNum() const;
  std::string asStr() const;
};

// Interface entre la sandbox et le materiel (ou des mocks dans les tests virtuels)
struct ScriptHost {
  virtual ~ScriptHost() {}
  // Ecran
  virtual int width() const { return 240; }
  virtual int height() const { return 135; }
  virtual void clear(const std::string& /*col*/) {}
  virtual void rect(int /*x*/, int /*y*/, int /*w*/, int /*h*/, const std::string& /*col*/) {}
  virtual void fillRect(int /*x*/, int /*y*/, int /*w*/, int /*h*/, const std::string& /*col*/) {}
  virtual void roundRect(int /*x*/, int /*y*/, int /*w*/, int /*h*/, int /*r*/, const std::string& /*col*/) {}
  virtual void circle(int /*x*/, int /*y*/, int /*r*/, const std::string& /*col*/) {}
  virtual void fillCircle(int /*x*/, int /*y*/, int /*r*/, const std::string& /*col*/) {}
  virtual void line(int /*x1*/, int /*y1*/, int /*x2*/, int /*y2*/, const std::string& /*col*/) {}
  virtual void tri(int /*x1*/, int /*y1*/, int /*x2*/, int /*y2*/, int /*x3*/, int /*y3*/, const std::string& /*col*/) {}
  virtual void card(int /*x*/, int /*y*/, int /*w*/, int /*h*/, const std::string& /*col*/) {}
  virtual void bar(int /*x*/, int /*y*/, int /*w*/, int /*h*/, double /*frac*/, const std::string& /*col*/) {}
  virtual void text(int /*x*/, int /*y*/, const std::string& /*s*/, const std::string& /*col*/,
                    const std::string& /*align*/, int /*size*/) {}
  virtual int textW(const std::string& s) const { return (int)s.size() * 6; }
  // Entrees
  virtual bool inputFlag(const std::string& /*name*/) const { return false; }
  virtual bool keyPressed(const std::string& /*k*/) const { return false; }
  virtual bool keyHeld(const std::string& /*k*/) const { return false; }
  virtual std::string chars() const { return ""; }
  virtual double dt() const { return 0.016; }
  // Audio
  virtual void beep(int /*freq*/, int /*ms*/) {}
  virtual void tone(int /*midi*/, int /*ms*/) {}
  virtual void click() {}
  virtual void notify() {}
  virtual void errSound() {}
  // Stockage prive bac-a-sable
  virtual std::string readData(const std::string& /*file*/) { return ""; }
  virtual bool writeData(const std::string& /*file*/, const std::string& /*data*/) { return false; }
  virtual bool existsData(const std::string& /*file*/) { return false; }
  // Systeme
  virtual void toast(const std::string& /*msg*/) {}
  virtual std::string timeStr() const { return "12:00"; }
  virtual std::string dateStr() const { return "01/01/2026"; }
  virtual int battery() const { return 100; }
  virtual uint32_t millis() const { return 0; }
  virtual int randRange(int lo, int hi) { return lo <= hi ? lo : hi; }
  virtual void requestExit() {}
  // Reseau (autorise seulement si permission wifi)
  virtual bool wifiOk() const { return false; }
  virtual std::string httpGet(const std::string& /*url*/) { return ""; }
  // API materielle sandboxee (Grove G1/G2 & EXT G13/G15 uniquement)
  virtual std::string i2cScan() { return ""; }
  virtual int i2cRead(int /*addr*/, int /*reg*/) { return -1; }
  virtual bool i2cWrite(int /*addr*/, int /*reg*/, int /*val*/) { return false; }
  virtual void pinModeSafe(int /*pin*/, int /*mode*/) {}
  virtual int digitalReadSafe(int /*pin*/) { return 0; }
  virtual void digitalWriteSafe(int /*pin*/, int /*val*/) {}
  virtual void pwmWriteSafe(int /*pin*/, int /*duty*/) {}
};

struct ExprParser;

class Engine {
  friend struct ExprParser;
public:
  Engine();
  bool load(const std::string& source, ScriptHost* host);
  bool callHook(const char* name); // "on_start" / "on_update" / "on_draw"
  bool hasHook(const char* name) const;
  bool hasError() const { return _hasError; }
  const std::string& error() const { return _error; }
  int errorLine() const { return _errorLine; }
  void setOpLimit(uint32_t limit) { _opLimit = limit; }
  Value getGlobal(const std::string& name) const;
  Value readVar(const std::string& name) const { return getVar(name); }
  void setGlobal(const std::string& name, const Value& v);
  void reset();

private:
  struct Stmt {
    enum Kind {
      EMPTY = 0, ASSIGN, IDX_ASSIGN, EXPR,
      IF, ELSEIF, ELSE,
      WHILE, FOR,
      FUNC, RETURN, BREAK, END
    };
    Kind kind;
    int line;
    int jumpEnd;     // index de END associe
    int jumpAlt;     // index de ELSEIF / ELSE / END suivant
    std::string name;
    std::string expr1;
    std::string expr2;
    std::string expr3;
    std::vector<std::string> params;
  };

  struct FuncDef {
    int bodyStart;
    int bodyEnd;
    std::vector<std::string> params;
  };

  struct Scope {
    std::map<std::string, Value> locals;
  };

  ScriptHost* _host = nullptr;
  std::vector<Stmt> _stmts;
  std::map<std::string, FuncDef> _funcs;
  std::map<std::string, Value> _globals;
  std::vector<Scope> _scopes;
  uint32_t _ops = 0;
  uint32_t _opLimit = 25000;
  int _callDepth = 0;
  bool _hasError = false;
  int _errorLine = 0;
  std::string _error;
  bool _breaking = false;
  bool _returning = false;
  Value _retVal;

  void fail(int line, const std::string& msg);
  bool compile(const std::string& source);
  bool execRange(int start, int end);
  Value evalExpr(const std::string& expr, int line);
  Value callFunc(const std::string& name, const std::vector<Value>& args, int line);
  Value getVar(const std::string& name) const;
  void setVar(const std::string& name, const Value& v);
};

} // namespace CardScript
