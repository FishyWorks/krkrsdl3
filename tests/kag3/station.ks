*skip
[eval exp="f.score = -100"]
*visit
[iscript]
f.depth = kag.conductor.callStackDepth;
f.score += 4;
[endscript]
[return]
