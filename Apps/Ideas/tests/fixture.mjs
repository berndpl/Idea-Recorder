import { createServer } from "node:http";

const notes = Array.from({ length: 26 }, (_, index) => ({
  num: 26 - index,
  hasText: index === 0,
  // Note 2 as a Recorder too busy to read its files sends it: no date.
  createdUtc: index === 24 ? "" : "2026-12-17T00:00:00Z",
  // Note 23: transcribed, nothing said.
  ...(index === 3 ? { noSpeech: true } : {}),
  ...(index === 0 ? {
    model: "gpt-transcribe+gpt-4o-transcribe-diarize",
    languages: "de,en",
    makesInsights: true,
    markdown: { model: "gpt-5.4-mini", estimatedCostUSD: 0.0021 },
    insights: {
      title: "Garden", topic: "Planning", takeaways: ["Plant herbs.", "Use pots.", "Water regularly."],
      mindMapCenter: "Garden", mindMapBranches: ["Herbs", "Pots", "Water", "Sun"],
      visualMark: {
        version: 1,
        metaphor: "A measured line opens into an ascending arc, capturing growth from precision into flow.",
        strokes: [{
          width: 3,
          points: [30, 150, 58, 150, 74, 137, 88, 118, 111, 98, 133, 76, 160, 58],
        }],
        dots: [{ x: 58, y: 150, radius: 4 }, { x: 160, y: 58, radius: 5 }],
      },
      madeBy: "gpt-5.4-mini", estimatedCostUSD: 0.00052,
      actions: {
        category: "writing",
        tasks: [{ title: "Buy pots", detail: "by Friday" }],
        groceries: [], places: [],
        writing: { kind: "post", title: "My herb garden", audience: "friends", keyPoints: ["Herbs", "Pots"],
                   draft: "This spring I start a herb garden." },
        meeting: { topic: "", when: "", attendees: [], agenda: [], questions: [] },
      },
    },
  } : {}),
}));
const wave = Buffer.from(
  "524946462600000057415645666d74201000000001000100803e0000007d00000200100064617461020000000000",
  "hex",
);
const png = Buffer.from("89504e470d0a1a0a0000000d49484452", "hex");
const screenshots = [
  { name: "screenshot-0001.png", size: png.length },
  { name: "screenshot-0002-20261217-1352-note-16-menu.png", size: png.length },
  { name: "../evil.png", size: png.length },
];
let busySent = false;
const server = createServer(async (request, response) => {
  const url = new URL(request.url, "http://127.0.0.1");
  const number = Number(url.searchParams.get("num"));
  if (url.pathname === "/api/notes") {
    const offset = Number(url.searchParams.get("offset"));
    response.writeHead(200, { "Content-Type": "application/json" });
    const limit = Math.min(50, Math.max(1, Number(url.searchParams.get("limit") ?? 25) || 25));
    // FIXTURE_NOTE_MS: per-note delay, as a real Recorder reading its SD card (~450 ms).
    const perNote = Number(process.env.FIXTURE_NOTE_MS ?? 0);
    if (perNote) await new Promise((done) => setTimeout(done, perNote * Math.min(limit, notes.length - offset)));
    response.end(JSON.stringify({ total: notes.length, offset, limit, items: notes.slice(offset, offset + limit) }));
  } else if (url.pathname === "/api/screenshots") {
    response.writeHead(200, { "Content-Type": "application/json" });
    response.end(JSON.stringify({ items: screenshots }));
  } else if (url.pathname === "/screenshot" && url.searchParams.get("name").startsWith("screenshot-")) {
    response.writeHead(200, { "Content-Type": "image/png" });
    response.end(png);
  } else if (url.pathname === "/txt" && number === 26) {
    response.writeHead(200, { "Content-Type": "text/plain" });
    response.end("A new transcript.\n");
  } else if (url.pathname === "/md" && number === 26) {
    response.writeHead(200, { "Content-Type": "text/markdown" });
    response.end("A new transcript.\n\n- First point\n- Second point\n");
  } else if ((url.pathname === "/wav" || url.pathname === "/mp3") && process.env.FIXTURE_BUSY_ONCE && !busySent) {
    // A Recorder already sending a file to another app.
    busySent = true;
    response.writeHead(503, { "Content-Type": "text/plain", "Retry-After": "1" });
    response.end("Busy sending another file");
  } else if (url.pathname === "/wav" && number === 26) {
    const audio = Buffer.concat([wave, Buffer.alloc(128 * 1024)]);
    response.writeHead(200, { "Content-Type": "audio/wav", "Content-Length": audio.length });
    response.write(audio.subarray(0, 64 * 1024));
    setTimeout(() => response.end(audio.subarray(64 * 1024)), 250);
  } else if (url.pathname === "/mp3" && number === 26) {
    response.writeHead(200, { "Content-Type": "audio/mpeg" });
    response.end(Buffer.from([0xff, 0xf3, 0x44, 0xc4, 0, 0, 0, 0]));
  } else if (url.pathname === "/wav" && number === 1) {
    response.writeHead(302, { Location: "/wav?num=26" });
    response.end();
  } else {
    response.writeHead(404);
    response.end();
  }
});
server.listen(0, "127.0.0.1", () => console.log(server.address().port));
