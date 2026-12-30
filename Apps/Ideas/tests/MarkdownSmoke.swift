/// Checks how the Recorder's Markdown splits into blocks for the note view.
@main struct MarkdownSmoke {
    static func main() {
        let blocks = MarkdownBlock.parse("""
            ## Plan
            First thought
            continues here.

            1. Build the app
            2) Share the code
              - nested point
                that wraps
            * star item

            **Anna:** Last words.
            #hashtag stays text
            """)
        let expected: [MarkdownBlock] = [
            .heading(level: 2, text: "Plan"),
            .paragraph("First thought continues here."),
            .listItem(marker: "1.", depth: 0, text: "Build the app"),
            .listItem(marker: "2.", depth: 0, text: "Share the code"),
            .listItem(marker: "•", depth: 1, text: "nested point that wraps"),
            .listItem(marker: "•", depth: 0, text: "star item"),
            .paragraph("**Anna:** Last words. #hashtag stays text"),
        ]
        precondition(blocks == expected, "\(blocks)")
        precondition(MarkdownBlock.parse("\n\n").isEmpty)
        // The whole note is one string, so one selection can span it.
        let text = MarkdownStyle.attributed("## Plan\nFirst **bold** words.\n\n- one\n- two").string
        precondition(text == "Plan\nFirst bold words.\n•\tone\n•\ttwo", text)
        print("MarkdownSmoke ok")
    }
}
