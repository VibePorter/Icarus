#include "ComputerScreens.h"

namespace icarus::movie {
static bool call(MoviePlayer& player,const std::string& method,const std::vector<MovieValue>& args,std::string& error){
    MovieValue ignored;StartupReport report; // not the player's, as it can be in the middle of a script
    if(player.runtime.invokeMethod("_root."+method,args,ignored,report))return true;
    error=report.status;return false;
}
// Their clips are there after the first frames
static bool settle(MoviePlayer& player,std::string& error){
    for(unsigned frame=0;frame<2;++frame)if(!player.advance(1./30,error))return false;
    return true;
}
bool ComputerScreens::openLogin(MoviePlayer& player,const std::string& username,std::string& error){ // 0x7F1DC0
    // It has no window before it knows whether it is locked. TODO: it is after a failed hack, 0x7F1AB0
    return settle(player,error)&&call(player,"MainAuthentication.setIsTerminalLocked",{MovieValue(false)},error)&&
        call(player,"MainAuthentication.setUsername",{MovieValue(username)},error)&&
        call(player,"MainAuthentication.IScaleformInterface_onControllerReady",{},error);
}
bool ComputerScreens::showPassword(MoviePlayer& player,const std::string& password,std::string& error){
    const std::string window="_root.MainAuthentication.loginWindow_mc.";
    return player.runtime.setVariable(window+"m_password_str",MovieValue(password),error)&&
        player.runtime.setVariable(window+"passwordBox_mc.password_txt.text",MovieValue(password),error);
}
bool ComputerScreens::answer(MoviePlayer& player,bool valid,std::string& error){
    return call(player,"MainAuthentication.processPasswordValidationResult",{MovieValue(valid)},error);
}
bool ComputerScreens::openMailbox(MoviePlayer& player,const std::vector<Mail>& mails,std::string& error){
    if(!settle(player,error))return false;
    double index=0;
    for(const auto& mail:mails)if(!call(player,"Main.addMailToMailBox",{MovieValue(index++),MovieValue(mail.from),MovieValue(double(mail.picture)),
        MovieValue(mail.to),MovieValue(mail.read),MovieValue(std::string()),MovieValue(mail.subject),MovieValue(mail.text),MovieValue(double(mail.type))},error))return false;
    return call(player,"Main.IScaleformInterface_onControllerReady",{},error);
}
}
