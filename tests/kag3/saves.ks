*start
[if exp="System.getArgument('-kag-case') != 'write'"]
[eval exp="f.token = -1"][s]
[endif]
[macro name=caption]
[emb exp="mp.name"][r]
[endmacro]
[image layer=base storage=coast.bmp]
[eval exp="f.token = 41"]
[call storage=chapter.ks target=*visit]
[eval exp="f.token += 1"]
*returned
[s]
