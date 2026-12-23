#include "Mission2xCardMagic.h"

namespace mission
{
void Mission2xCardMagic::begin(Ms now, uint32_t seed, uint16_t saved)
{
    // The attempt seed alone repeats one of three plans too often; the start time (ms) evens it out.
    s_.begin((uint8_t)((uint8_t)id_ - (uint8_t)MissionId::M2_1), saved, seed ^ (uint32_t)now);
    announced_ = false;
}

void Mission2xCardMagic::finishIf(MissionStep &out, bool leaving) const
{
    const uint8_t earned = s_.evidence();
    if ((earned & EVIDENCE_BONUS) || (leaving && earned))
    {
        out.done = true;
        out.evidence = earned;
        out.memory = s_.memory();
    }
}

MissionStep Mission2xCardMagic::step(Ms, const Observation &obs)
{
    MissionStep out;
    const bool secretGame = !adv2::info(s_.index()).childProgram;
    if (!announced_)
    {
        announced_ = true;
        if (secretGame)
            out.add(FeedbackKind::CARD_SECRET, s_.nextSecret());
    }
    const CardEvent &e = obs.card;
    switch (e.kind)
    {
    case CardEvent::Kind::NONE:
        break;
    case CardEvent::Kind::ADD:
        switch (s_.add(e.code))
        {
        case adv2::ADDED: out.add(FeedbackKind::CARD_ADDED, e.code); break;
        case adv2::FULL: out.add(FeedbackKind::CARD_REFUSED, adv2::REFUSED_FULL); break;
        case adv2::NOT_ALLOWED: out.add(FeedbackKind::CARD_REFUSED, adv2::REFUSED_NOT_ALLOWED); break;
        case adv2::NOT_NOW: out.add(FeedbackKind::CARD_REFUSED, adv2::REFUSED_NOT_NOW); break;
        }
        break;
    case CardEvent::Kind::OOPS:
    {
        const uint8_t n = s_.count();
        const uint8_t last = n ? s_.steps()[n - 1] : 0;
        if (s_.oops())
            out.add(FeedbackKind::CARD_REMOVED, last);
        else
            out.add(FeedbackKind::CARD_REFUSED, adv2::REFUSED_EMPTY);
        break;
    }
    case CardEvent::Kind::CLEAR:
        s_.clear();
        out.add(FeedbackKind::CARDS_CLEARED);
        break;
    case CardEvent::Kind::RUN_DONE:
    {
        const adv2::Verdict v = s_.finish(e.run);
        out.add(FeedbackKind::CARD_RESULT, v.msg);
        if (v.askGuess)
            out.add(FeedbackKind::CARD_ASK);
        else if (v.win)
            out.add(FeedbackKind::CARD_STARS, s_.stars());
        if (secretGame)
            out.add(FeedbackKind::CARD_SECRET, s_.nextSecret());
        finishIf(out, false);
        break;
    }
    case CardEvent::Kind::ANSWER:
    {
        const adv2::Verdict v = s_.answer(e.yes);
        out.add(FeedbackKind::CARD_RESULT, v.msg);
        if (v.win)
            out.add(FeedbackKind::CARD_STARS, s_.stars());
        finishIf(out, false);
        break;
    }
    case CardEvent::Kind::LEAVE:
        finishIf(out, true);
        break;
    }
    return out;
}
} // namespace mission
