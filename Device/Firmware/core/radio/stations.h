// The radio's stations. This list is content: change it freely, nothing else depends on it but the count.
//
// Only addresses are listed here, no sound. No terms for this use were found. The owner chose on 2026-12-29 to publish the list;
// before you sell a product with it, ask the broadcasters.
//
// The owner's choice (2026-12-26). Two public broadcasters, MP3 without a login:
//   Deutschlandradio: the first two addresses are the ones its own pages deutschlandfunk.de and deutschlandfunkkultur.de
//     play. Nova's follows the same pattern. Each leads to a changing server (one redirect).
//   ORF: https://fm4.orf.at does not show the address of its stream; this one answers on ORS's server, the ORF's own
//     transmitter company.
// All four answered with MP3 at 128 kbit/s and titles on 2026-12-26.
#pragma once

namespace radio {

struct Station { const char* name; const char* url; };
constexpr int kStations = 4;
constexpr Station kStation[kStations] = {
    {"Deutschlandfunk", "https://st01.sslstream.dlf.de/dlf/01/128/mp3/stream.mp3"},
    {"Deutschlandfunk Kultur", "https://st02.sslstream.dlf.de/dlf/02/128/mp3/stream.mp3"},   // the default (spec 2.9)
    {"Deutschlandfunk Nova", "https://st03.sslstream.dlf.de/dlf/03/128/mp3/stream.mp3"},
    {"FM4", "https://orf-live.ors-shoutcast.at/fm4-q1a"},
};

}  // namespace radio
