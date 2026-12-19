#include "profiles/ProfileState.h"

#include <assert.h>
#include <string.h>

int main() {
    profiles::ProfileDirectory directory;
    assert(!directory.active().valid);
    assert(!directory.link(11, 12, "Maya"));
    profiles::ProfileState initial{100, 1};
    assert(directory.restore(initial));
    assert(!directory.link(11, 32, "Maya"));
    assert(!directory.link(11, 12, ""));
    assert(!directory.link(11, 12, "\xed\xa0\x80"));
    char tooLong[profiles::kNameBytes + 2];
    memset(tooLong, 'x', sizeof tooLong - 1);
    tooLong[sizeof tooLong - 1] = 0;
    assert(!directory.link(11, 12, tooLong));
    assert(directory.link(11, 12, "Maya"));
    assert(!directory.link(11, 13, "Arun"));
    assert(!directory.link(22, 12, "Arun"));
    assert(directory.link(22, 13, "Arun"));
    assert(!directory.link(33, 14, "Other"));
    assert(directory.selectCard(12));

    auto saved = directory.snapshot();
    saved.children[0].progress.bestStars[0] = 3;
    saved.children[0].programIds[0] = 101;
    saved.children[1].programIds[0] = 202;
    assert(directory.restore(saved));
    missions::ProgressView progress;
    assert(directory.read(11, 1, progress) && progress.bestStars[0] == 3);
    assert(!directory.read(11, 2, progress));
    assert(!directory.selectCard(14) && directory.active().profileId == 11);
    assert(directory.selectCard(13));
    assert(directory.read(22, 1, progress) && progress.bestStars[0] == 0);
    assert(!directory.read(11, 1, progress));
    assert(directory.selectCard(12));
    assert(directory.snapshot().children[0].programIds[0] == 101);
    assert(directory.snapshot().children[1].programIds[0] == 202);
    assert(strcmp(directory.snapshot().children[1].displayName, "Arun") == 0);

    saved.activeId = 99;
    assert(!directory.restore(saved) && directory.active().profileId == 11);
}
