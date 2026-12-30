// The adapter's own LeaveFormFor and FormRefuses, compiled against a small world.
// The core half is SpellInfo::CheckShapeshift and HandleCancelAuraOpcode as the
// pinned core has them, cut down to what the two functions reach.

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

using uint32 = std::uint32_t;
#define LOG_INFO(...) ((void)0)

enum SpellCastResult
{
    SPELL_FAILED_NOT_SHAPESHIFT,
    SPELL_FAILED_ONLY_SHAPESHIFT,
    SPELL_CAST_OK
};
enum AuraType
{
    SPELL_AURA_MOD_SHAPESHIFT
};
enum
{
    CMSG_CANCEL_AURA
};

struct SpellInfo
{
    uint32 Id;
    bool notShifted;  // SPELL_ATTR0_NOT_SHAPESHIFTED
    uint32 onlyForm;  // the one form it needs, 0 for none
    SpellCastResult CheckShapeshift(uint32 form) const
    {
        if (onlyForm)
            return form == onlyForm ? SPELL_CAST_OK : SPELL_FAILED_ONLY_SHAPESHIFT;
        return form && notShifted ? SPELL_FAILED_NOT_SHAPESHIFT : SPELL_CAST_OK;
    }
};

struct AuraEffect
{
    uint32 id;
    uint32 GetId() const { return id; }
};

struct WorldPacket
{
    explicit WorldPacket(int, int) {}
    uint32 value{0};
    WorldPacket& operator<<(uint32 v)
    {
        value = v;
        return *this;
    }
    void rpos(int) {}
};

struct Player;
struct WorldSession
{
    Player* player;
    int cancels{0};
    void HandleCancelAuraOpcode(WorldPacket& packet);
};

struct Player
{
    using AuraEffectList = std::vector<AuraEffect*>;
    uint32 form{0};
    bool combat{false};
    bool cancelable{true};
    AuraEffect aura{0};
    AuraEffectList auras;
    WorldSession session{this};
    bool hasSession{true};

    void Shift(uint32 newForm, uint32 spell)
    {
        form = newForm;
        aura.id = spell;
        auras = {&aura};
    }
    uint32 GetShapeshiftForm() const { return form; }
    bool IsInCombat() const { return combat; }
    AuraEffectList const& GetAuraEffectsByType(AuraType) const { return auras; }
    WorldSession* GetSession() { return hasSession ? &session : nullptr; }
    std::string GetName() const { return "Zug"; }
};

void WorldSession::HandleCancelAuraOpcode(WorldPacket& packet)
{
    ++cancels;
    if (!player->cancelable || player->auras.empty() || player->aura.id != packet.value)
        return;
    player->form = 0;
    player->auras.clear();
}

// ADAPTER

int failures = 0;
void Check(char const* what, bool ok)
{
    if (ok)
        return;
    std::printf("FAIL %s\n", what);
    ++failures;
}

int main()
{
    SpellInfo const hearthstone{8690, true, 0};
    SpellInfo const anyForm{100, false, 0};
    SpellInfo const catOnly{200, false, 1};

    {
        Player who;
        who.Shift(1, 768);
        Check("a form refuses the hearthstone", FormRefuses(&who, &hearthstone));
        Check("the form is left for it", LeaveFormFor(&who, &hearthstone) && who.form == 0);
        Check("by one cancel, as a client sends it", who.session.cancels == 1);
        Check("and nothing refuses it then", !FormRefuses(&who, &hearthstone));
        Check("with no form there is nothing to leave",
              !LeaveFormFor(&who, &hearthstone) && who.session.cancels == 1);
    }
    {
        Player who;
        who.Shift(1, 768);
        Check("a spell any form may cast leaves it alone",
              !LeaveFormFor(&who, &anyForm) && who.form == 1);
        Check("and so does one that needs this form",
              !LeaveFormFor(&who, &catOnly) && who.form == 1);
        Player other;
        other.Shift(5, 5487);
        Check("a spell that needs another form is not helped by leaving this one",
              !LeaveFormFor(&other, &catOnly) && other.form == 5);
    }
    {
        Player who;
        who.Shift(5, 5487);
        who.combat = true;
        Check("nobody leaves a form in combat",
              !LeaveFormFor(&who, &hearthstone) && who.form == 5 && who.session.cancels == 0);
    }
    {
        Player who;
        who.Shift(1, 768);
        who.cancelable = false;
        Check("a form the core keeps is not reported as left",
              !LeaveFormFor(&who, &hearthstone) && FormRefuses(&who, &hearthstone));
        who.hasSession = false;
        Check("nor is one without a session", !LeaveFormFor(&who, &hearthstone));
        Check("nor is anything of nobody's",
              !LeaveFormFor(nullptr, &hearthstone) && !LeaveFormFor(&who, nullptr));
    }
    if (failures)
        return 1;
    std::printf("cast form: all checks passed\n");
    return 0;
}
