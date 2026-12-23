#ifndef MISSION_SIM_PROFILES_H
#define MISSION_SIM_PROFILES_H

#include "Ports.h"

// SIMULATED child and progress, kept in RAM only, for development before the durable profile and
// storage code exists. Never part of a production build: the robot uses it only when
// ELXIE_SIM_PROFILES is defined (platformio.ini, development environment). Progress is lost at reboot.
// Behaves like the real store must (objectives merged, one award per attempt key).

namespace mission
{
class SimProfiles : public ProfilePort, public ProgressPort
{
public:
    ProfileInfo active() override
    {
        ProfileInfo p;
        p.valid = true;
        p.robotId = 1;
        p.generation = 1;
        p.profileId = 1;
        return p;
    }
    uint32_t allocateAttemptId() override { return ++lastAttempt_; }

    bool read(uint32_t, uint32_t, ProgressView &out) override
    {
        out.revision = revision_;
        for (uint8_t i = 0; i < MISSION_COUNT; i++)
        {
            out.bestStars[i] = objectiveStars(evidence_[i]);
            out.memory[i] = memory_[i];
        }
        return true;
    }

    CommitReply commit(const Candidate &c) override
    {
        CommitReply r;
        for (uint8_t i = 0; i < applied_ && i < KEYS; i++)
            if (keys_[i] == c.key)
            {
                r.status = CommitStatus::ALREADY_APPLIED;
                r.revision = revision_;
                r.bestStars = objectiveStars(evidence_[(uint8_t)c.key.missionId - 1]);
                return r;
            }
        const uint8_t m = (uint8_t)c.key.missionId;
        if (m < 1 || m > MISSION_COUNT || !validObjectives(c.evidence) || c.stars != objectiveStars(c.evidence))
        {
            r.status = CommitStatus::FAILED;
            return r;
        }
        if (c.expectedRevision != revision_)
        {
            r.status = CommitStatus::CONFLICT;
            r.revision = revision_;
            return r;
        }
        evidence_[m - 1] |= c.evidence;
        if (!memory_[m - 1])
            memory_[m - 1] = c.memory;
        revision_++;
        keys_[applied_ % KEYS] = c.key;
        applied_++;
        r.status = CommitStatus::COMMITTED;
        r.revision = revision_;
        r.bestStars = objectiveStars(evidence_[m - 1]);
        return r;
    }

private:
    static constexpr uint8_t KEYS = 16;
    uint32_t lastAttempt_ = 0;
    uint32_t revision_ = 0;
    uint8_t evidence_[MISSION_COUNT] = {};
    uint16_t memory_[MISSION_COUNT] = {};
    AttemptKey keys_[KEYS];
    uint32_t applied_ = 0;
};
} // namespace mission

#endif // MISSION_SIM_PROFILES_H
