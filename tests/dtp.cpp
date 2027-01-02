#include "render.h"
#include "cdcFile/FileHelpers.h"
#include "cdc/dtp/lookat.h"
#include "cdc/dtp/soundplex.h"
#include "cdcSound/CinematicCues.h"
#include "cdcResource/DTPTypes.h"
#include "game/dtp/camerashake.h"
#include "game/dtp/hiteffect.h"
#include "game/dtp/weaponsettings.h"
#include "cdcScript/NativeInit.h"
#include "cdcResource/GenericSection.h"
#include "cdcWorld/Scenario.h"
#include "cdc/dtp/objectproperties/intermediatemesh.h"
#include "cdc/dtp/objecttypes/uberobject.h"
#include "game/LightAnimation.h"
#include "game/LogicInput.h"
#include "game/PlayerControls.h"
#include "game/dtp/playercontrols.h"
#include "game/dtp/augmentation.h"
#include "game/dtp/gfxvideo.h"
#include "game/dtp/objective.h"
#include "game/dtp/pickup.h"

char *cdc::FSHelper_ReadFile(const char*) { return nullptr; }

static std::vector<Part> fixture() {
    Part logic{7, 1, std::vector<char>(0x34)};
    logic.cross(0, 9, 0);
    logic.put(4, 2);
    logic.local(8, 0x10);
    logic.put(0x10, 1);
    logic.put(0x14, 1);
    logic.local(0x18, 0x1C);
    logic.put(0x1C, 4);
    logic.local(0x20, 0x28);
    logic.put(0x28, 710);

    Part pickup{7, 2, std::vector<char>(0x4C)};
    pickup.cross(4, 9, 0);
    pickup.put(0x20, 89);
    pickup.put(0x24, 0x0302);
    pickup.put(0x28, 4);
    pickup.put(0x30, 3);

    Part objective{7, 3, std::vector<char>(0x6C)};
    objective.put(0x08, 4);
    objective.local(0x24, 0x34);
    objective.put(0x28, 1);
    objective.put(0x2C, 1);
    objective.local(0x30, 0x3C);
    objective.cross(0x38, 9, 0);
    objective.put(0x3C + 8, 1);
    objective.local(0x3C + 0xC, 0x54);
    objective.put(0x3C + 0x10, 1);
    objective.local(0x3C + 0x14, 0x58);
    objective.put(0x54, 942);
    objective.put(0x58, 671);
    objective.put(0x5C, 1);

    Part mission{7, 4, std::vector<char>(6)};
    mission.put(0, 21);
    mission.bytes[4] = 2;
    Part mesh{7, 5, std::vector<char>(8)};
    mesh.put(0, 66);
    mesh.byId(4, 0, 10);
    Part keycode{7, 6, std::vector<char>(8)};
    keycode.put(0, 1);
    keycode.put(4, 48 | 49u << 16);
    Part email{7, 7, std::vector<char>(0x24)};
    email.put(4, 33 | 57u << 16);
    email.put(0xC, 2);
    email.byId(0x10, 7, 18);
    email.bytes[0x14] = 1;
    email.byId(0x18, 7, 14); // shipped ones are references too
    Part sender{7, 18, std::vector<char>(8)};
    sender.put(4, 116);
    Part television{7, 8, std::vector<char>(20)};
    television.put(0, 1);
    television.put(4, 1);
    television.local(8, 12);
    television.put(12, 9);
    Part show{7, 9, std::vector<char>(0x20)};
    show.local(0xC, 0x10);
    show.local(0x10, 0x14);
    show.local(0x18, 0x1C);
    show.put(0x1C, 56);
    Part scenario{7, 11, std::vector<char>(0x20)};
    scenario.put(0, 77);
    scenario.put(4, 2);
    scenario.local(8, 0x10);
    scenario.put(0xC, 1);
    scenario.cross(0x10, 9, 0);
    scenario.put(0x14, 40 | 33 << 16);
    scenario.put(0x1C, 41 | 65535u << 16);
    Part text{0, 10, {'f','i','x','t','u','r','e','\0'}};
    Part augmentation{7, 12, std::vector<char>(0x10 + 2 * 0x5C + 8)};
    augmentation.put(0, 2);
    augmentation.local(4, 0x10);
    augmentation.put(8, 1);
    augmentation.local(0xC, 0x10 + 2 * 0x5C);
    augmentation.put(0x10 + 0x18, 500);
    augmentation.put(0x6C + 8, 1);
    augmentation.put(0x6C + 0x10, 13);
    augmentation.put(0x10 + 2 * 0x5C + 4, 1);
    Part upgrade{7, 13, std::vector<char>(0x20)};
    upgrade.put(0, 3500);
    Part action{7, 14, std::vector<char>(0x1C)}; // starts with its name
    action.local(0, 0x10);
    std::memcpy(&action.bytes[0x10], "crouch", 7);
    action.bytes[5] = 3, action.put(8, 2), action.local(0xC, 0x18);
    action.bytes[0x18] = 7, action.bytes[0x19] = char(200);
    Part screen{7, 15, std::vector<char>(0x98 + 8)}; // retail's are longer
    screen.local(0, 0x98);
    screen.put(0x94, 9622);
    std::memcpy(&screen.bytes[0x98], "keypad", 7);
    Part paper{7, 16, std::vector<char>(0x74)};
    paper.put(0, 81);
    paper.local(4, 0x1C), paper.put(8, 1);
    paper.local(0xC, 0x38), paper.put(0x10, 1);
    paper.put(0x14, 1), paper.local(0x18, 0x4C);
    paper.put(0x1C, 82 | 83 << 16), paper.put(0x1C + 0x14, 2), paper.local(0x1C + 0x18, 0x54);
    paper.put(0x38, 84 | 85 << 16), paper.bytes[0x38 + 4] = 1, paper.put(0x38 + 8, 3);
    paper.local(0x4C, 0x64), paper.put(0x50, 90);
    paper.local(0x54, 0x64), paper.put(0x58, 91);
    paper.local(0x5C, 0x69), paper.put(0x60, 92);
    std::memcpy(&paper.bytes[0x64], "news\0more", 10);
    Part book{7, 17, std::vector<char>(0x20)};
    book.put(0, 93u << 16);
    book.put(8, 94);
    Part video{7, 19, std::vector<char>(0xB0)};
    for (uint32_t at : {0u, 4u, 8u}) video.local(at, 0xA0);
    video.local(0xC, 0x1C), video.put(0x10, 1); // tracks
    video.local(0x14, 0x50), video.put(0x18, 2); // cues
    video.bytes[0x1C + 0x10] = 1, video.put(0x1C + 0x14, 3), video.put(0x1C + 0x18, 0x3F000000);
    video.local(0x1C + 0x20, 0x90), video.put(0x1C + 0x24, 1);
    video.put(0x54, 1500), video.local(0x58, 0x70), video.put(0x5C, 2);
    video.put(0x64, 2500);
    video.local(0x70, 0xA0), video.local(0x74, 0xA4), video.local(0x88, 0xA4);
    video.put(0x90, 100), video.put(0x94, 200), video.put(0x98, 95);
    std::memcpy(&video.bytes[0xA0], "add\0E", 6);
    Part tutorial{7, 20, std::vector<char>(0xC)};
    tutorial.put(0, 96), tutorial.put(4, 19);
    Part settings{7, 35, std::vector<char>(0x310)};
    settings.put(0x70, 0x42700000), settings.put(0x74, 0x40A00000), settings.put(0x80, 0x3FC00000); // 60, 5, 1.5
    settings.put(0x2E4, 40), settings.put(0x2E8, 0x42C80000); // 100
    settings.put(0x1D4, 2), settings.local(0x1D8, 0x300), settings.put(0x300, 11), settings.put(0x304, 18); // noises
    settings.put(0x280, 2), settings.local(0x284, 0x2F0); // curves, two share their points
    settings.put(0x2B0, 1), settings.local(0x2B4, 0x2F8);
    settings.put(0x2F4, 0x3F000000), settings.put(0x2F8, 0x41200000), settings.put(0x2FC, 0x40000000); // (0, 0.5), (10, 2)
    Part weapon{7, 30, std::vector<char>(0x700)};
    weapon.put(0x18, 3);
    weapon.put(0x1C, 10);
    weapon.put(0x11C, 0x41000000); // 8
    weapon.put(0x3C + 0x20 + 0xC, 15);
    weapon.put(0x3C + 4 * 0x20 + 0x14, 0x3F000000); // 0.5
    weapon.put(0xDC, 5);
    weapon.put(0x540, 0x42C80000); // 100
    weapon.put(0xFC, 0x41700000); // 15
    weapon.put(0x100, 0x40000000), weapon.put(0x544, 0x40400000), weapon.put(0x548, 0x41F00000), weapon.put(0x54C, 0x40400000); // 2, 3, 30, 3
    weapon.local(0x3D0, 0x6F0); // not used
    weapon.put(0x504, 0x3F000000); // 0.5
    weapon.put(0x568, 1);
    weapon.put(0x580, 0x41400000); // 12
    weapon.put(0x6A0, 2);
    weapon.local(0x6A4, 0x6C0);
    weapon.put(0x6C0, 7);
    weapon.put(0x6C4, 6);
    weapon.put(0x6D4, uint32_t(-1));
    weapon.put(0x6DC, 0x41A00000); // 20
    Part shake{7, 31, std::vector<char>(0x488)};
    shake.put(0, 1);
    shake.put(0x134 + 0x80, 0x41200000); // 10
    shake.put(0x42C, 0x3F800000); // 1
    shake.put(0x484, 1);
    Part effects{7, 32, std::vector<char>(0x24)};
    effects.put(0x10, 0x2071);
    effects.put(0x1C, 33);
    effects.put(0x20, 0xFFFF);
    Part effect{7, 33, std::vector<char>(0x24)};
    effect.put(0, 34);
    effect.local(4, 0x10);
    effect.put(0x10, 0x2001);
    effect.put(0x18, 1 << 16 | 3);
    effect.put(0x20, 0xFFFF);
    Part particles{7, 34, std::vector<char>(0x20 + 2 * 0x244 + 0x10)};
    particles.local(8, 0x20);
    particles.put(0xC, 2);
    const uint32_t second = 0x20 + 0x244;
    particles.put(second + 0x162, 100 << 16 | 25);
    particles.put(second + 0xB8, 12);
    particles.local(second + 0x208, 0x20 + 2 * 0x244);
    particles.put(second + 0x20C, 2);
    particles.byId(second + 0x21C, 0, 10);
    particles.put(second + 0x228, 0x01040104);
    particles.put(0x20 + 2 * 0x244 + 8, 0x41C80000); // 25
    Part colors{7, 36, std::vector<char>(0xC + 2 * 0x10)};
    colors.put(0, 0x40000000), colors.put(4, 2), colors.local(8, 0xC);
    colors.put(0x1C, 0x3F800000), colors.put(0x20, 0x40400000), colors.put(0x24, 0xFF);
    Part rotations{7, 37, std::vector<char>(0xC + 2 * 0x14)};
    rotations.put(0, 0x40A00000), rotations.put(4, 2), rotations.local(8, 0xC);
    rotations.put(0x20 + 4, 0x43340000), rotations.put(0x20 + 0x10, 0x3F800000);
    return {logic, pickup, objective, mission, mesh, keycode, email, television, show, text, scenario, augmentation, upgrade, action, screen, paper, book, sender, video, tutorial, settings, weapon, shake, effects, effect, particles, colors, rotations};
}

// Parts of different lengths, one of them with a sound, and kinds that name places on the object
static std::vector<Part> timeline() {
    Part effect{7, 50, std::vector<char>(0x60)};
    effect.byId(0, 7, 51), effect.local(4, 0x10); // as in the files, a pointer and not a plain id
    effect.put(0x10, 0x2000), effect.put(0x14, 1), effect.put(0x18, uint32_t(-2) << 16 | 0x100);
    effect.put(0x20, 10 << 16 | 0x4001), effect.put(0x28, 68), effect.byId(0x2C, 7, 52), effect.put(0x30, 0x3F000000);
    effect.put(0x38, 2 << 16 | 0x2001), effect.put(0x40, 1 << 16 | 3), effect.put(0x44, 7);
    Part kinds{7, 51, std::vector<char>(0x10 + 0x244 + 4)};
    kinds.local(8, 0x10), kinds.put(0xC, 1);
    kinds.local(0x10 + 0x10, 0x254), kinds.local(0x10 + 0x138, 0x256);
    kinds.put(0x254, uint32_t(-127) << 16 | uint16_t(-2));
    kinds.put(0x10 + 0xEC, 69 << 16), kinds.put(0x10 + 0x18C, 70 << 16);
    // A call as of the exploding door: a resource that names a native script, and what it is for
    effect.bytes.resize(0xA0);
    effect.put(0x48, 11 << 16 | 0x2001), effect.put(0x50, 72), effect.local(0x54, 0x60), effect.put(0x58, 0xFFFF);
    effect.put(0x5C, 77), effect.put(0x98, 2), effect.local(0x9C, 0x5C), effect.local(0x1C, 0x98);
    effect.put(0x60, 0x01020EEF), effect.local(0x64, 0x68);
    effect.byId(0x68, 7, 53), effect.local(0x6C, 0x78);
    effect.put(0x78, 0x09080DE8), effect.local(0x7C, 0x80);
    effect.local(0x84, 0x88), effect.byId(0x88, 7, 52);
    Part shake{7, 52, std::vector<char>(0x488)}, native{7, 53, std::vector<char>(0x40)};
    native.put(0x1C, 0x02020538), native.local(0x20, 0x30), native.put(0x30, 0x50E);
    return {effect, kinds, shake, native};
}

// Input maps and the movies of HUD groups
static std::vector<Part> controls() {
    auto text = [](Part& p, uint32_t at, const char* s) { std::memcpy(p.bytes.data() + at, s, std::strlen(s) + 1); };
    auto input = [&](uint32_t id, const char* name) {
        Part p{7, id, std::vector<char>(0x30)};
        p.local(0, 0x10), p.put(4, 2), text(p, 0x10, name);
        return p;
    };
    Part map{7, 40, std::vector<char>(0x24)};
    map.local(0, 0x18), map.put(4, 3), map.local(8, 0xC), text(map, 0x18, "calm");
    for (uint32_t i = 0; i < 3; i++) { // handles, like the shipped ones. The last is not there
        map.put(0xC + i * 4, i < 2 ? 41 + i : 999);
        map.fixups[2].push_back((0xC + i * 4) / 4 | 7 << 25);
    }
    Part blank{7, 43, std::vector<char>(0xC)}; // no inputs
    Part table{7, 44, std::vector<char>(0x80)};
    table.local(0, 8), table.put(4, 3);
    table.put(8, 1), table.local(0x10, 0x38), table.put(0x14, 2);
    table.put(0x18, 4), table.put(0x24, 0); // nothing
    table.put(0x28, 9), table.local(0x30, 0x48), table.put(0x34, 2);
    table.local(0x38, 0x58), table.put(0x3C, 50), table.local(0x40, 0x64);
    table.local(0x48, 0x70), table.put(0x50, 0); // and one without a movie
    table.local(0x58 + 8, 0x7C), table.put(0x7C, 18);
    table.put(0x64, 1), table.byId(0x64 + 8, 7, 41); // a movie of its own
    table.local(0x70 + 8, 0x54), table.put(0x54, 25);
    return {map, input(41, "locomotionwalk"), input(42, "talk"), blank, table};
}

int main() {
    GenericSection generic;
    DTPDataSection dtpHandler;
    ResolveSection *handlers[16] = {};
    handlers[0] = &generic;
    handlers[7] = &dtpHandler;
    auto load = [&](SectionRecord& record, const std::vector<Part>& parts) {
        auto file = build(parts);
        drm::Plan plan;
        CHECK(drm::decode(file.data(), file.size(), plan));
        CHECK(record.load<storage>(plan, file.data(), handlers, 1, [](uint32_t, ResolveSection&, uint32_t) {}));
    };

    for (unsigned attempt = 0; attempt < 2; ++attempt) {
        SectionRecord first, later;
        auto parts = fixture();
        load(first, parts);
        load(later, parts);
        auto *logic = getDtp<LogicInputBlob>(1);
        CHECK(logic && !std::strcmp(logic->name, "fixture"));
        auto *weapon = getDtp<dtp::WeaponSettings>(30);
        CHECK(weapon && weapon->flags == 3 && weapon->magazine == 10 && weapon->spreadMax == 8 && weapon->interval == .5f && weapon->damageType == 1 && weapon->damage == 12);
        CHECK(weapon->numBursts == 5 && weapon->bursts[1].shotsMax == 15 && weapon->bursts[4].pauseMax == .5f && weapon->rangePeople == 100 && weapon->noise == 15);
        CHECK(weapon->noiseSilenced == 2 && weapon->nearestPeople == 3 && weapon->bandFar == 30 && weapon->bandNear == 3);
        CHECK(weapon->numMarks == 2 && weapon->marks[0].surface == 7 && weapon->marks[0].picture == 6 && weapon->marks[1].picture == -1 && weapon->marks[1].size == 20);
        auto *settings = getDtp<dtp::NpcSettings>(35);
        CHECK(settings && settings->chanceNear == 40 && settings->nearDistance == 100 && !settings->threatFull.count && settings->disturbancePartly.count == 2);
        CHECK(settings->coverWay == 60 && settings->coverKeepAway == 5 && settings->coverSpacing == 1.5f);
        CHECK(settings->numIgnoredNoises == 2 && settings->ignoredNoises[0] == 11 && settings->ignoredNoises[1] == 18);
        CHECK(settings->disturbancePartly.points[0].seconds == .5f && settings->disturbancePartly.points[1].metres == 10 && settings->threatPartly.points[0].seconds == 2);
        auto *colors = getDtp<dtp::LightColors>(36);
        CHECK(colors && colors->seconds == 2 && colors->numKeys == 2 && colors->keys[1].time == 1 && colors->keys[1].scale == 3 && colors->keys[1].color.bytes == 0xFF);
        auto *rotations = getDtp<dtp::LightRotations>(37);
        CHECK(rotations && rotations->seconds == 5 && rotations->numKeys == 2 && rotations->keys[1].degrees == 180 && rotations->keys[1].axis[2] == 1);
        auto *shake = getDtp<dtp::CameraShake>(31);
        CHECK(shake && shake->kind == 1 && shake->forward.amplitude == 10 && shake->seconds == 1 && shake->keepsOld == 1);
        auto *effects = getDtp<dtp::HitEffects>(32);
        CHECK(effects && effects->choices[0].Surface() == 7 && effects->choices[0].effect == 33 && effects->choices[1].bits == dtp::HitEffects::end);
        auto *effect = getDtp<dtp::HitEffect>(33);
        CHECK(effect && effect->parts->Type() == dtp::HitEffect::Particles && effect->parts->Half(1) == 1 && effect->parts->Next()->bits == dtp::HitEffect::Part::end);
        auto *particles = getDtp<dtp::ParticleKinds>(34);
        CHECK(particles && particles->numKinds == 2 && !particles->kinds[0].material && !(particles->kinds[0].numSpeeds & 15));
        const auto& kind = particles->kinds[1];
        CHECK(kind.material == first.get(9)->wrapped() && kind.life == 12 && kind.colorTimes[0] == 25 && kind.colorTimes[1] == 100);
        CHECK(kind.numSpeeds == 2 && kind.speeds[1].percent == 25 && kind.columns == 4 && kind.rows == 1 && kind.tiles == 4 && kind.firstTile == 1);
        CHECK(logic->mainNode.asGateNode()->nodes[0].asIndirectNode()->dtpIndex == 710);
        auto *pickup = getDtp<dtp::Pickup>(2);
        CHECK(pickup && !std::strcmp(pickup->scaleformPath4, logic->name) && !pickup->scaleformPathC);
        CHECK(pickup->nameStringIndex == 89 && pickup->width == 2 && pickup->height == 3 && pickup->stack == 4);
        CHECK(pickup->category == dtp::Pickup::kPrimaryWeapon);
        auto *objective = getDtp<dtp::Objective>(3);
        CHECK(objective && objective->missionDtpId == 4 && objective->numRestrictedDomains == 1);
        CHECK(!std::strcmp(objective->restrictedDomains[0].groupName, "fixture") && objective->numLocatorGroups == 1);
        CHECK(objective->locatorGroups[0].streamUnitIds[0] == 942);
        CHECK(objective->locatorGroups[0].locators[0].introId == 671 && objective->locatorGroups[0].locators[0].startActive);
        CHECK(getDtp<dtp::Mission>(4)->flags == 2);
        auto *mesh = getDtp<dtp::IntermediateMesh>(5);
        CHECK(mesh && mesh->m_type == 66 && mesh->pRenderModel == first.get(9)->wrapped());
        CHECK(getDtp<dtp::Keycode>(6)->stridx_code == 49 && getDtp<dtp::Keycode>(6)->stridx_username == 48);
        auto *screen = getDtp<dtp::ScaleformScreen>(15);
        CHECK(screen && screen->movie == 9622 && !std::strcmp(screen->path, "keypad"));
        auto *mail = getDtp<dtp::EMail>(7);
        CHECK(mail && mail->stridx_subject == 33 && mail->stridx_body == 57 && mail->type == 2 && mail->hasReaction == 1 && DTPDataSection::getId(mail->reaction) == 14);
        CHECK(DTPDataSection::getId(mail->picture) == 18 && getDtp<dtp::EMailPicture>(18)->texture == 116);
        auto *action = getDtp<NativeAction>(14);
        CHECK(action && !std::strcmp(action->name, "crouch") && action->kind == 3 && action->numKinds == 2 && action->kinds[0] == 7 && action->kinds[1] == 200);
        CHECK(getDtp<dtp::TvProgram>(8)->entries[0].showDtpId == 9);
        auto *scenario = getDtp<dtp::Scenario>(11);
        CHECK(scenario && scenario->scriptTypeId == 77 && scenario->count == 2 && scenario->keepsState == 1);
        CHECK(!std::strcmp(scenario->units[0].name, "fixture") && scenario->units[0].unitId == 40 && scenario->units[0].parentUnitId == 33);
        CHECK(!scenario->units[1].name && scenario->units[1].unitId == 41 && scenario->units[1].parentUnitId == 65535);
        auto *augmentation = getDtp<dtp::Augmentation>(12);
        CHECK(augmentation && augmentation->numNodes == 2 && !augmentation->nodes[0].isUpgrade && augmentation->nodes[0].cost == 500);
        CHECK(augmentation->nodes[1].isUpgrade && augmentation->nodes[1].upgradeId == 13);
        CHECK(augmentation->numLinks == 1 && augmentation->links[0].from == 0 && augmentation->links[0].to == 1);
        CHECK(getDtp<dtp::AugmentationUpgrade>(13)->cost == 3500);
        auto *paper = getDtp<dtp::Newspaper>(16);
        CHECK(paper && paper->stridx_name == 81 && paper->numMainArticles == 1 && paper->numSecondaryArticles == 1 && paper->numAds == 1);
        CHECK(paper->mainArticles[0].stridx_headline == 82 && paper->mainArticles[0].stridx_text == 83 && !paper->mainArticles[0].hasCondition);
        CHECK(paper->mainArticles[0].numImages == 2 && paper->mainArticles[0].images[1].texture == 92 && !std::strcmp(paper->mainArticles[0].images[1].name, "more"));
        CHECK(paper->secondaryArticles[0].stridx_headline == 84 && paper->secondaryArticles[0].hasCondition && paper->secondaryArticles[0].conditionType == 3);
        CHECK(paper->ads[0].texture == 90 && !std::strcmp(paper->ads[0].name, "news"));
        auto *book = getDtp<dtp::IReader>(17);
        CHECK(book && book->stridx_title == 93 && book->stridx_text == 94);
        auto *video = getDtp<dtp::GfxVideo>(getDtp<dtp::Tutorial>(20)->video);
        CHECK(getDtp<dtp::Tutorial>(20)->stridx_title == 96 && video && !std::strcmp(video->path, "add") && video->numTracks == 1 && video->numCues == 2);
        const auto& track = video->tracks[0];
        CHECK(track.isSpeech && track.language == 3 && track.volume == 0.5f && track.numSubtitles == 1);
        CHECK(track.subtitles[0].start == 100 && track.subtitles[0].end == 200 && track.subtitles[0].stridx_text == 95);
        const auto& cue = video->cues[0];
        CHECK(cue.time == 1500 && cue.numActions == 2 && !std::strcmp(cue.actions[0].action, "add") && !std::strcmp(cue.actions[0].console, "E"));
        CHECK(!cue.actions[0].pc && !cue.actions[1].action && !std::strcmp(cue.actions[1].pc, "E"));
        CHECK(video->cues[1].time == 2500 && !video->cues[1].numActions);
        first.clear();
        CHECK(getDtp<LogicInputBlob>(1) == logic);
        CHECK(getDtp<dtp::IReader>(17) == book);
#ifdef ICARUS_NATIVE_RESOURCES
        CHECK(getDtp<dtp::IntermediateMesh>(5)->pRenderModel == later.get(9)->wrapped());
#endif
        CHECK(getDtp<dtp::TvShow>(9)->ptr->ptr->ptr->soundPlexDtp == 56);
        later.clear();
        CHECK(!getDtp<LogicInputBlob>(1) && !getDtp<dtp::TvShow>(9) && !getDtp<dtp::IReader>(17));
    }

    {
        CHECK(CONTROLS_Allows(40, Control::Fire) && HUD_Shows(44, 4, HudPart::Health)); // everything without the data
        SectionRecord record;
        load(record, controls());
        CHECK(!std::strcmp(getDtp<dtp::InputMap>(40)->name, "calm") && getDtp<dtp::InputMap>(40)->numInputs == 3);
        CHECK(CONTROLS_Allows(40, Control::Walk) && CONTROLS_Allows(40, Control::Use) && !CONTROLS_Allows(40, Control::Fire) && !CONTROLS_Allows(40, Control::Strafe));
        CHECK(CONTROLS_Allows(0, Control::Fire) && CONTROLS_Allows(43, Control::Fire));
        CHECK(HUD_Shows(44, 1, HudPart::Health) && !HUD_Shows(44, 1, HudPart::Reticle) && !HUD_Shows(44, 4, HudPart::Health));
        CHECK(HUD_Shows(44, 9, HudPart::Reticle) && !HUD_Shows(44, 9, HudPart::Health) && !HUD_Shows(44, 7, HudPart::Health) && HUD_Shows(0, 7, HudPart::Health));
        CHECK(getDtp<dtp::HudGroups>(44)->groups[0].entries[0].delay == 50);
    }
    if (native) for (int change = 0; change < 4; change++) {
        auto parts = controls();
        if (change == 0) parts[0].put(4, 500);
        if (change == 1) parts[4].put(4, 500);
        if (change == 2) parts[4].put(0x14, 0x40000000);
        if (change == 3) parts[4].bytes.resize(0x7C);
        if (change == 3) parts[4].fixups[0].clear();
        SectionRecord record;
        load(record, parts);
        CHECK(change ? !getDtp<dtp::HudGroups>(44) || change == 3 : !getDtp<dtp::InputMap>(40));
    }

    {
        SectionRecord record;
        load(record, timeline());
        const auto *effect = getDtp<dtp::HitEffect>(50);
        CHECK(effect && DTPDataSection::getId(effect->file) == 51);
        using Piece = dtp::HitEffect::Part;
        std::vector<const Piece*> found;
        const auto note = [&](const Piece& part) { found.push_back(&part); };
        CHECK(effect->Play(0, 2, note) && found.size() == 1); // up to, but not at the end
        CHECK(found[0]->What() == Piece::Sound && found[0]->SoundFollows() && !found[0]->SoundIsEverywhere() && found[0]->SoundMarker() == -2);
        const auto *sound = effect->Sound(*found[0]);
        CHECK(sound && sound->m_type == 2 && *static_cast<const uint32_t*>(sound->m_data) == 77);
        CHECK(effect->Play(2, 10, note) && found.size() == 2);
        CHECK(found[1]->What() == Piece::Effect && found[1]->Type() == dtp::HitEffect::Particles && found[1]->Half(1) == 1 && found[1]->Half(2) == 7);
        CHECK(!found[1]->Half(4)); // there is no more
        CHECK(effect->Play(10, 11, note) && found.size() == 3 && found[2]->Type() == dtp::HitEffect::Light);
        CHECK(DTPDataSection::getId(found[2]->Words()[1]) == 52 && effect->Real(*found[2], 2) == .5f && effect->Real(*found[2], 9) == 0.f);
        CHECK(!effect->Play(11, 12, note) && found.size() == 4 && found[3]->Type() == dtp::HitEffect::CallScript);
#ifdef ICARUS_NATIVE_RESOURCES
        const auto& call = effect->calls[found[3]->Words()[1]];
#else
        CinematicCue call;
        CHECK(CINEMATIC_ReadCall({}, found[3]->Words()[1], call));
#endif
        CHECK(call.script == 0x50E && DTPDataSection::getId(call.object) == 52);
        const auto& kind = getDtp<dtp::ParticleKinds>(51)->kinds[0];
        CHECK(kind.start.Value() == -2 && kind.attached.Value() == dtp::ParticleKind::Marker::none && !kind.turnsSpeed.Value());
        CHECK(kind.id == 69 && kind.group == 70);
    }
    if (native) for (int change = 0; change < 6; change++) {
        auto parts = timeline();
        if (change == 0) parts[0].put(0x58, 0xF001); // without an end
        if (change == 1) parts[0].put(0x48, 11 << 16 | 0xF001), parts[0].bytes.resize(0xA0); // longer than the file
        if (change == 2) parts[0].put(0x10, 0x1000); // a sound without its pointer
        if (change == 3) parts[0].put(0x98, uint32_t(-1)); // no sound
        if (change == 5) parts[0].put(0x20, 10 << 16 | 0x2001), parts[0].put(0x30, 0xFFFF); // a light without its time
        if (change == 4) parts[1].put(0xC, 2); // fewer kinds than it says
        SectionRecord record;
        load(record, parts);
        CHECK(!getDtp<dtp::HitEffect>(50) == (change != 4) && !getDtp<dtp::ParticleKinds>(51) == (change == 4));
    }
#ifdef ICARUS_NATIVE_RESOURCES
    {
        auto parts = timeline();
        parts[3].put(0x1C, 0x05020538); // a call of nothing, the other parts stay
        SectionRecord record;
        load(record, parts);
        const auto *effect = getDtp<dtp::HitEffect>(50);
        CHECK(effect && !effect->calls[0].script && !effect->calls[0].object);
    }
#endif

    if (native) {
        SectionRecord record;
        auto parts = fixture();
        parts[0].put(0x1C, 2);
        parts[0].fixups[0].back() = 0x10; // gate's child points back to the same gate
        parts[1].bytes.resize(0x48);
        parts[2].put(0x2C, 500);
        parts[10].put(4, 3);
        parts[15].put(0x14, 99); // more pictures than there are
        parts[16].bytes.resize(0x1C); // incomplete iReader record
        load(record, parts);
        CHECK(!getDtp<dtp::Newspaper>(16));
        CHECK(!getDtp<dtp::IReader>(17));
        CHECK(!getDtp<LogicInputBlob>(1) && !getDtp<dtp::Pickup>(2) && !getDtp<dtp::Objective>(3) && !getDtp<dtp::Scenario>(11));
    }
}
