#include "Mission2xCardMagic.h"

namespace mission
{
void Mission2xCardMagic::begin(Ms, uint32_t)
{
    s_.begin((uint8_t)((uint8_t)id_ - (uint8_t)MissionId::M2_1));
    announced_ = false;
}

void Mission2xCardMagic::finishIf(MissionStep &out, bool leaving) const
{
    const uint8_t best = s_.bestStars();
    if (best >= 3 || (leaving && best >= 1))
    {
        out.done = true;
        out.stars = best;
        out.evidence = (uint8_t)(EVIDENCE_BASE | (best >= 3 ? EVIDENCE_BONUS : 0));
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
            out.add(FeedbackKind::CARD_STARS, s_.bestStars());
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
            out.add(FeedbackKind::CARD_STARS, s_.bestStars());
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
