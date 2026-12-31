#include "render.h"
#include "cdcFile/FileHelpers.h"
#include "cdcResource/DTPTypes.h"
#include "game/dtp/camerashake.h"
#include "game/dtp/hiteffect.h"
#include "game/dtp/weaponsettings.h"
#include "cdcScript/NativeInit.h"
#include "cdcResource/GenericSection.h"
#include "cdcWorld/Scenario.h"
#include "cdc/dtp/objectproperties/intermediatemesh.h"
#include "cdc/dtp/objecttypes/uberobject.h"
#include "game/LogicInput.h"
#include "game/dtp/augmentation.h"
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
    keycode.put(4, 49u << 16);
    Part email{7, 7, std::vector<char>(20)};
    email.put(4, 33 | 57u << 16);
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
    Part action{7, 14, std::vector<char>(12)}; // starts with its name
    action.local(0, 4);
    std::memcpy(&action.bytes[4], "crouch", 7);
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
    Part weapon{7, 17, std::vector<char>(0x700)};
    weapon.put(0x18, 3);
    weapon.put(0x1C, 10);
    weapon.put(0x11C, 0x41000000); // 8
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
    Part shake{7, 18, std::vector<char>(0x488)};
    shake.put(0, 1);
    shake.put(0x134 + 0x80, 0x41200000); // 10
    shake.put(0x42C, 0x3F800000); // 1
    shake.put(0x484, 1);
    Part effects{7, 19, std::vector<char>(0x24)};
    effects.put(0x10, 0x2071);
    effects.put(0x1C, 20);
    effects.put(0x20, 0xFFFF);
    Part effect{7, 20, std::vector<char>(0x24)};
    effect.put(0, 21);
    effect.local(4, 0x10);
    effect.put(0x10, 0x2001);
    effect.put(0x18, 1 << 16 | 3);
    effect.put(0x20, 0xFFFF);
    Part particles{7, 21, std::vector<char>(0x20 + 2 * 0x244 + 0x10)};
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
    return {logic, pickup, objective, mission, mesh, keycode, email, television, show, text, scenario, augmentation, upgrade, action, screen, paper, weapon, shake, effects, effect, particles};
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
        auto *weapon = getDtp<dtp::WeaponSettings>(17);
        CHECK(weapon && weapon->flags == 3 && weapon->magazine == 10 && weapon->spreadMax == 8 && weapon->interval == .5f && weapon->damageType == 1 && weapon->damage == 12);
        CHECK(weapon->numMarks == 2 && weapon->marks[0].surface == 7 && weapon->marks[0].picture == 6 && weapon->marks[1].picture == -1 && weapon->marks[1].size == 20);
        auto *shake = getDtp<dtp::CameraShake>(18);
        CHECK(shake && shake->kind == 1 && shake->forward.amplitude == 10 && shake->seconds == 1 && shake->keepsOld == 1);
        auto *effects = getDtp<dtp::HitEffects>(19);
        CHECK(effects && effects->choices[0].Surface() == 7 && effects->choices[0].effect == 20 && effects->choices[1].bits == dtp::HitEffects::end);
        auto *effect = getDtp<dtp::HitEffect>(20);
        CHECK(effect && effect->parts[0].type == dtp::HitEffect::Particles && effect->parts[0].index == 1 && effect->parts[1].bits == dtp::HitEffects::end);
        auto *particles = getDtp<dtp::ParticleKinds>(21);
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
        CHECK(getDtp<dtp::Keycode>(6)->stridx_code == 49);
        auto *screen = getDtp<dtp::ScaleformScreen>(15);
        CHECK(screen && screen->movie == 9622 && !std::strcmp(screen->path, "keypad"));
        CHECK(getDtp<dtp::EMail>(7)->stridx_body == 57);
        CHECK(!std::strcmp(getDtp<NativeAction>(14)->name, "crouch"));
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
        first.clear();
        CHECK(getDtp<LogicInputBlob>(1) == logic);
#ifdef ICARUS_NATIVE_RESOURCES
        CHECK(getDtp<dtp::IntermediateMesh>(5)->pRenderModel == later.get(9)->wrapped());
#endif
        CHECK(getDtp<dtp::TvShow>(9)->ptr->ptr->ptr->soundPlexDtp == 56);
        later.clear();
        CHECK(!getDtp<LogicInputBlob>(1) && !getDtp<dtp::TvShow>(9));
    }

    if (native) {
        SectionRecord record;
        auto parts = fixture();
        parts[0].put(0x1C, 2);
        parts[0].fixups[0].back() = 0x10; // gate's child points back to the same gate
        parts[1].bytes.resize(0x48);
        parts[2].put(0x2C, 500);
        parts[10].put(4, 3);
        parts[15].put(0x14, 99); // more pictures than there are
        load(record, parts);
        CHECK(!getDtp<dtp::Newspaper>(16));
        CHECK(!getDtp<LogicInputBlob>(1) && !getDtp<dtp::Pickup>(2) && !getDtp<dtp::Objective>(3) && !getDtp<dtp::Scenario>(11));
    }
}
