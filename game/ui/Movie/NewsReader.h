#pragma once
#include "Player.h"

namespace icarus::movie {
// The electronic newspaper, a movie over the whole picture.
struct NewsReader {
    struct Text { std::string name,headline,article,secondHeadline,secondArticle; };
    // After MoviePlayer::start. The pictures are names given to MoviePlayer::addPicture. Null for no articles.
    static bool open(MoviePlayer&,const Text*,const std::vector<std::string>& headlinePictures,const std::vector<std::string>& ads,std::string& error);
    // Lets it slide away. It calls NewsReader_StopInteracting at the end.
    static bool close(MoviePlayer&,std::string& error);
};
}
