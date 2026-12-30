#pragma once

// A level that is loaded directly has none of the story behind it, so none of the scenarios that
// put its people and things into it were started. The developers left a chooser for this in the
// master unit of each region: a menu with four options. These functions do what the menu does.

// Chooses an option, 1 to 4, after the master unit was loaded and processed once. False if there is
// no chooser, or it is not ready or does not know the option.
bool Story_ChooseChapter(int option);
