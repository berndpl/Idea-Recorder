// Is this somebody else's collection of recordings? Then the card is never written (REQ-MIG-1).
#pragma once
namespace services {
// Looks at names only and knows no particular layout. Recorder-like is: a sound file with a text or
// data file of the same name beside it, a WAV on a card with a list, or two WAVs with numbers in their path.
// One lone sound file, music without texts, photos and documents are ordinary.
// `readable` is false if a folder could not be read.
bool looksLikeRecorder(bool& readable);
}
