*start
[iscript]
Plugins.link("dirlist.dll");
Plugins.link("util_generic.dll");
Plugins.link("PackinOne.dll");
tf.files = getDirList("scenario/");
tf.digest = Digest.sha256("桜A", tpdmLittleEndian);
tf.pack = System.dataPath + "test.pbd";
tf.saved = Scripts.saveDataPack(tf.pack, ["星", 42]);
tf.loaded = Scripts.loadDataPack(tf.pack);
[endscript]
[s]
