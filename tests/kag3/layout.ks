*start
[cm][font size=26 italic=1]
[eval exp="tf.custom = kag.current._fontSize, tf.italic = kag.current.lineLayer.font.italic"]
[resetfont]
[eval exp="tf.reset = kag.current._fontSize, tf.wasItalic = kag.current.lineLayer.font.italic"]
[font size=32 bold=true color=0xffffff][delay speed=25]
[eval exp="tf.speed = kag.actualChSpeed"]
[ruby text=うみ][eval exp="tf.ruby = kag.current.currentRuby"]海
[eval exp="tf.after = kag.current.currentRuby"]
[r][nowait][eval exp="tf.fast = kag.actualChSpeed"]月と星。[endnowait]
[eval exp="tf.normal = kag.actualChSpeed"][r][s]
