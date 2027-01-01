*start
[iscript]
class Ledger extends KAGPlugin {
    function Ledger() {
        super.KAGPlugin();
        kag.tagHandlers.ledger = add incontextof this;
    }
    function add(elm) {
        f.trace += elm.note + kag.conductor.callStackDepth;
        f.points += +elm.value;
        return 0;
    }
}
var auditPlugin = new Ledger();
kag.addPlugin(auditPlugin);
f.trace = "";
f.points = 1;
try {
    Scripts.exec("throw new Exception('ledger rejected');");
} catch (err) {
    f.caught = err.message;
}
Scripts.exec("f.points *= 2;");
[endscript]
[macro name=bookentry]
[ledger note=%name value=%value|4]
[endmacro]
[macro name=pair]
[bookentry name=%name value=%value]
[bookentry name=%name]
[endmacro]
[call storage=ledger.ks target=*outer]
[ledger note="戻" value=1]
[iscript]
delete kag.tagHandlers.ledger;
kag.removePlugin(auditPlugin);
[endscript]
*done
[s]
