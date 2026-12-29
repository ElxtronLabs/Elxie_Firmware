#include "MissionRunner.h"

#include "MissionConfig.h"
#include "Progression.h"

namespace mission
{
void MissionRunner::begin(ProfilePort *profile, ProgressPort *progress)
{
    release();
    profile_ = profile;
    progress_ = progress;
    phase_ = Phase::IDLE;
    detached_ = false;
}

void MissionRunner::release()
{
    if (live_)
        live_->~Mission();
    live_ = nullptr;
    mission_ = nullptr;
}

Mission *MissionRunner::find(MissionId id)
{
    release();
    switch (progression::adventureOf(id))
    {
    case 1: live_ = adventure1::create(id, &storage_); break;
    case 2: live_ = adventure2::create(id, &storage_); break;
    case 3: live_ = adventure3::create(id, &storage_); break;
    case 4: live_ = adventure4::create(id, &storage_); break;
    default: break; // more adventures are added here
    }
    return live_;
}

StepResult MissionRunner::result(bool stop) const
{
    StepResult r;
    r.phase = phase_;
    r.manualDriveAllowed = phase_ == Phase::RUNNING;
    r.stopMotion = stop || phase_ == Phase::EVALUATING || phase_ == Phase::CANCELLED || phase_ == Phase::FAILED;
    r.stars = phase_ == Phase::COMPLETED ? stars_ : 0;
    if (phase_ == Phase::RUNNING && mission_)
    {
        r.obstacleStopCm = mission_->obstacleStopCm();
        r.obstacleClearCm = mission_->obstacleClearCm();
    }
    return r;
}

MissionRunner::BeginResult MissionRunner::startAttempt(MissionId mission, Ms now)
{
    if (!profile_ || !progress_)
        return BeginResult::STORE_ERROR;
    if (busy())
        return BeginResult::BUSY;
    const ProfileInfo who = profile_->active();
    if (!who.valid)
        return BeginResult::NO_PROFILE;
    if (progression::adventureOf(mission) == 0)
        return BeginResult::UNKNOWN_MISSION;
    ProgressView view;
    if (!progress_->read(who.profileId, who.generation, view))
        return BeginResult::STORE_ERROR;
    if (!progression::unlocked(mission, view.bestStars))
        return BeginResult::LOCKED;
    Mission *m = find(mission);
    if (!m)
        return BeginResult::UNKNOWN_MISSION;
    const uint32_t attempt = profile_->allocateAttemptId();
    if (attempt == 0)
        return BeginResult::STORE_ERROR;

    key_.robotId = who.robotId;
    key_.generation = who.generation;
    key_.profileId = who.profileId;
    key_.attemptId = attempt;
    key_.missionId = mission;
    mission_ = m;
    phase_ = Phase::PREPARING;
    phaseSince_ = now;
    detached_ = false;
    warned_ = false;
    invited_ = false;
    conflicts_ = 0;
    stars_ = 0;
    saved_ = view.memory[(uint8_t)mission - 1];
    return BeginResult::OK;
}

StepResult MissionRunner::cancel(Ms now)
{
    (void)now;
    if (phase_ == Phase::PREPARING || phase_ == Phase::RUNNING)
        phase_ = Phase::CANCELLED;
    return result(true);
}

StepResult MissionRunner::evaluate(Ms now)
{
    StepResult r;
    const CommitReply reply = progress_->commit(candidate_);
    switch (reply.status)
    {
    case CommitStatus::COMMITTED:
    case CommitStatus::ALREADY_APPLIED:
        phase_ = Phase::COMPLETED;
        stars_ = candidate_.stars;
        r = result();
        if (!detached_)
            r.add(FeedbackKind::CELEBRATE, reply.bestStars);
        return r;
    case CommitStatus::CONFLICT:
    {
        ProgressView view;
        if (conflicts_ < cfg::MAX_CONFLICT_RETRIES &&
            progress_->read(key_.profileId, key_.generation, view))
        {
            conflicts_++;
            candidate_.expectedRevision = view.revision; // merging objectives makes a resubmit safe
            return result();
        }
        break; // out of retries: treated as a failure below
    }
    case CommitStatus::PENDING:
        r = result();
        if (!warned_ && since(now, phaseSince_) >= cfg::COMMIT_WARN_MS)
        {
            warned_ = true;
            if (!detached_)
                r.add(FeedbackKind::SAVE_PROBLEM);
        }
        return r;
    case CommitStatus::FAILED:
        break;
    }
    phase_ = Phase::FAILED;
    r = result(true);
    if (!detached_)
        r.add(FeedbackKind::SAVE_PROBLEM);
    return r;
}

StepResult MissionRunner::step(Ms now, const Observation &obs)
{
    if (phase_ == Phase::IDLE || phase_ == Phase::COMPLETED || phase_ == Phase::CANCELLED || phase_ == Phase::FAILED)
        return result();

    // The child changed under us: unfinished play is cancelled; a result already submitted still
    // resolves, for the child who earned it, and says nothing to the new one.
    const ProfileInfo who = profile_->active();
    if (!who.valid || who.profileId != key_.profileId || who.generation != key_.generation || who.robotId != key_.robotId)
    {
        if (phase_ == Phase::EVALUATING)
            detached_ = true;
        else
            return cancel(now);
    }

    StepResult r;
    switch (phase_)
    {
    case Phase::PREPARING:
        if (since(now, phaseSince_) < cfg::PREPARE_MS)
        {
            r = result();
            if (!invited_)
            {
                invited_ = true; // the invitation is given once
                r.add(FeedbackKind::INVITE, (uint8_t)key_.missionId);
            }
            return r;
        }
        mission_->begin(now, key_.attemptId * 2654435761u ^ key_.profileId, saved_);
        phase_ = Phase::RUNNING;
        phaseSince_ = now;
        return result();
    case Phase::RUNNING:
    {
        const MissionStep s = mission_->step(now, obs);
        if (s.done)
        {
            candidate_ = Candidate();
            candidate_.key = key_;
            candidate_.stars = objectiveStars(s.evidence);
            candidate_.evidence = s.evidence;
            candidate_.memory = s.memory;
            ProgressView view;
            if (!progress_->read(key_.profileId, key_.generation, view))
            {
                phase_ = Phase::FAILED;
                r = result(true);
                r.add(FeedbackKind::SAVE_PROBLEM);
                return r;
            }
            candidate_.expectedRevision = view.revision;
            phase_ = Phase::EVALUATING;
            phaseSince_ = now;
            warned_ = false;
            const StepResult e = evaluate(now);
            r = e;
            r.feedbackCount = 0; // what the child just did comes first, then the outcome of saving it
            for (uint8_t i = 0; i < s.feedbackCount; i++)
                r.add(s.feedback[i].kind, s.feedback[i].arg);
            for (uint8_t i = 0; i < e.feedbackCount; i++)
                r.add(e.feedback[i].kind, e.feedback[i].arg);
            return r;
        }
        r = result();
        for (uint8_t i = 0; i < s.feedbackCount; i++)
            r.add(s.feedback[i].kind, s.feedback[i].arg);
        return r;
    }
    case Phase::EVALUATING:
        return evaluate(now);
    default:
        return result();
    }
}
} // namespace mission
