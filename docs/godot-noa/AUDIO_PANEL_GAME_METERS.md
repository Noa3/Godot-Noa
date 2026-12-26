# Audio panel: levels of the running game

When a game runs from the editor, the meters in the Audio panel show the levels of the game's buses (the editor
mixer itself is silent). The game sends the peak levels about 20 times per second, only in debug runs from the
editor and only while something is louder than -80 dB. Volume, mute, solo, bypass and effect switches changed in
the panel while the game runs are passed on by the editor's live editing of resources (Debug > Synchronize Scene
Changes).
