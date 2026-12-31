#pragma once
#include "Player.h"

namespace icarus::movie {
// The movies of a computer. All functions are for after MoviePlayer::start and return false with an error.
struct ComputerScreens {
    struct Mail { std::string from,to,subject,text; uint32_t picture=0,type=0; bool read=false; };

    static bool openLogin(MoviePlayer&,const std::string& username,std::string& error);
    // Shows what the player has typed so far. The movie has a text field for it, which can't be typed into here
    static bool showPassword(MoviePlayer&,const std::string& password,std::string& error);
    static bool answer(MoviePlayer&,bool valid,std::string& error); // during ComputerAuthentication_ValidatePassword
    // A picture is the number of its texture and was given to MoviePlayer::addPicture by that name. 0 for none
    static bool openMailbox(MoviePlayer&,const std::vector<Mail>&,std::string& error);
};

// The password as it is typed. Keys are virtual key codes, so the language of the keyboard doesn't matter
struct TypedPassword {
    std::string text;
    bool answered=false; // the next key starts again

    bool press(unsigned key){ // whether the text has changed
        char typed=0;
        if(key>='0'&&key<='9')typed=char(key);
        else if(key>='A'&&key<='Z')typed=char(key-'A'+'a'); // the movie sends lower case anyway
        else if(key>=0x60&&key<=0x69)typed=char(key-0x60+'0'); // the number pad
        else if(key!=8)return false;
        if(answered){text.clear();answered=false;if(key==8)return true;}
        if(key==8){if(text.empty())return false;text.pop_back();return true;}
        if(text.size()>=15)return false;
        text+=typed;return true;
    }
};
}
