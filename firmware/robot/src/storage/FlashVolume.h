#pragma once

namespace flash_storage {

// Mount only. Blank volumes require explicit factory provisioning.
bool mount();
// Factory-only entry point. Use before normal mounting, with exclusive flash access.
// Refuses to format if any byte in the partition is programmed.
bool provisionErasedVolume();

}  // namespace flash_storage
