# Cutscene fast-forward and movie skip

Holding Select plays the game's in-engine cutscenes up to four times as fast and
skips its movies.

The game skips only the galaxy-arrival flight on later visits and, after the
first viewing, the final battle's movie. In-engine cutscenes change the world on
particular frames (switches, actor states, the camera, music), so jumping to their
end would leave it in a state the game never reaches. They run faster instead,
every frame of the game's own logic.

`GameScene::update` (Petari patch 0207) reports each frame of an in-engine
cutscene: the galaxy's opening camera, the arrival flight, the Power Star and
Grand Star sequences, and any demo the demo director runs. After each frame's
update, `MainLoopFramework::planNextFrame` decides whether the next frame
fast-forwards: while this frame was a cutscene frame and Select is held, up to three
frames in a row start at once instead of waiting for a retrace. The render pacer
runs them outside its cadence (`render_pacing.hpp`): they do not draw or enter its
cost averages, and they skip the work that only drawing uses (patch 0184). The
frame after them waits for its retrace; when they ran past it, that time is not
caught up as lateness: the retrace schedule restarts and the frame draws at the
pacer's interval (`native_video.md`). A device that cannot run four logic frames
in a retrace plays the cutscene as fast as it can and draws once per four logic
frames. On the RG35XX H the Space Junk opening, which draws every other retrace,
runs at 1.7 times its speed. Letting go, or the cutscene ending, returns to one
frame per retrace at once.

The game reads the controller once per logic frame, so a press counts once.
Messages still wait for A. Sound effects the game starts per frame start sooner
and fades it moves per frame finish sooner; music sequences and streams play from
the audio driver's sub-frame callback at their own pace.

A movie decodes one frame per logic frame against its own sound, so movies are not
fast-forwarded. Holding Select for 30 frames during one skips it the way the game
skips the final battle's movie: the player stops, the screen fades to black, open
subtitles close and the sequence carries on as after the movie's end.
