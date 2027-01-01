*start
[image layer=base storage=night.bmp]
[image layer=base page=back storage=day.bmp]
[eval exp="tf.before = kag.fore.base.getMainPixel(8, 8)"]
[trans layer=base method=crossfade time=450 children=false][wt canskip=false]
[cm][locate x=72 y=96]
[button graphic=key.bmp target=*hit]
[s]
*hit
[eval exp="f.hits = +f.hits + 1"]
[s]
