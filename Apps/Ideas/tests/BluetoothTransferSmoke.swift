import Foundation

// Checks BluetoothNoteTransfer against the firmware's codec and packet format.
// Build with Ideas/BluetoothNoteTransfer.swift. Optional arguments:
// <stream.adpcm> <reference.pcm> from tests/ble_audio_codec_test.cpp.
@main enum BluetoothTransferSmoke {
    static func main() throws {
        typealias T = BluetoothNoteTransfer
        let args = CommandLine.arguments
        if args.count == 3 {
            let stream = try Data(contentsOf: URL(fileURLWithPath: args[1]))
            let reference = try Data(contentsOf: URL(fileURLWithPath: args[2]))
            let expected = reference.withUnsafeBytes { Array($0.bindMemory(to: Int16.self)) }
            let decoded = T.decodeADPCM(stream, samples: expected.count)
            precondition(decoded == expected, "Swift decode differs from the firmware reference")
            print("adpcm decode matches firmware reference (\(expected.count) samples)")
        }

        // A reply in two data packets, then the end.
        var receiver = T.Receiver()
        func packet(_ kind: Character, _ bytes: [UInt8]) -> Data { Data([kind.asciiValue!] + bytes) }
        func data(_ offset: Int, _ bytes: [UInt8]) -> Data {
            packet("D", [UInt8(offset & 0xff), UInt8(offset >> 8 & 0xff), UInt8(offset >> 16 & 0xff), UInt8(offset >> 24)] + bytes)
        }
        precondition(receiver.feed(packet("H", Array("pcm 7 6 1 16000 0".utf8))) ==
            .started(.init(kind: "pcm", note: 7, payloadBytes: 6, samples: 1, sampleRate: 16000, start: 0)))
        precondition(receiver.feed(data(0, [1, 2, 3, 4])) == .progress(4))
        precondition(receiver.feed(data(4, [5, 6])) == .progress(6))
        precondition(receiver.feed(packet("E", Array("ok".utf8))) == .finished)
        precondition(receiver.wav() == Data([1, 2, 3, 4, 5, 6]))

        // A lost packet is caught, not saved as a short recording.
        var gappy = T.Receiver()
        _ = gappy.feed(packet("H", Array("pcm 7 6 1 16000 0".utf8)))
        precondition(gappy.feed(data(4, [5, 6])) == .failed(.incomplete(received: 0, expected: 6)))

        var list = T.Receiver()
        let text = Array("3 96044\n12 44\n".utf8)
        _ = list.feed(packet("H", Array("list 0 \(text.count) 0 0 0".utf8)))
        _ = list.feed(data(0, text))
        precondition(list.feed(packet("E", Array("ok".utf8))) == .finished)
        precondition(list.recordings() == [.init(note: 3, wavBytes: 96044), .init(note: 12, wavBytes: 44)])

        // An MP3 arrives as the file itself.
        var mp3 = T.Receiver()
        _ = mp3.feed(packet("H", Array("mp3 7 3 16000 16000 0".utf8)))
        _ = mp3.feed(data(0, [0xff, 0xf3, 0x44]))
        precondition(mp3.feed(packet("E", Array("ok".utf8))) == .finished)
        precondition(mp3.mp3() == Data([0xff, 0xf3, 0x44]) && mp3.wav() == nil)
        var notReady = T.Receiver()
        precondition(notReady.feed(packet("E", Array("error not ready".utf8))) == .failed(.recorder("not ready")))

        var missing = T.Receiver()
        precondition(missing.feed(packet("E", Array("error not found".utf8))) == .failed(.recorder("not found")))

        let wav = T.wav(samples: [0, 1, -1], sampleRate: 16000)
        precondition(wav.count == 50 && wav.prefix(4) == Data("RIFF".utf8))
        print("BluetoothTransferSmoke: ok")
    }
}
