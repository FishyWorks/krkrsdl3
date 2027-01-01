*start
[if exp="System.getArgument('-kag-case') == 'load'"]
[eval exp="f.score = -1"][s]
[endif]
[macro name=announce]
[emb exp="mp.who"]：[emb exp="mp.line"][r]
[endmacro]
[cm][nowait]出発。[endnowait][p]
[eval exp="f.score = 1"]
[call storage=station.ks target=*visit]
[eval exp="f.score += 2"]
*choose|分岐
[cm][nowait]
[announce who=桜 line=去哪儿？]
[link target=*sea]海へ[endlink][r]
[link target=*hill]山へ[endlink][r]
[endnowait][s]
*sea
[eval exp="f.route = 'sea'"]
[jump target=*finish]
*hill
[eval exp="f.route = 'hill'"]
*finish
[cm][nowait]
[if exp="f.route == 'sea'"]
[eval exp="f.score += 10"]海の駅
[else]
[eval exp="f.score += 20"]山の駅
[endif]
[endnowait][s]
