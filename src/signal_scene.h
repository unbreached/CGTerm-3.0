#ifndef SIGNAL_SCENE_H
#define SIGNAL_SCENE_H
enum ScenePage { COVER, MODEMS, BOARDS_STORY, WAREZ, DEMOSCENE, SCENE_PAGES };
void scene_draw(enum ScenePage page, unsigned ticks);
#endif
