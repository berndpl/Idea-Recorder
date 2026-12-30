import SwiftUI

struct WiFiSetupWaitingView: View {
    let name: String
    let message: String?
    @Environment(\.dismiss) private var dismiss

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            Text("Wi-Fi for \(name)").font(.headline)
            Text("Wake the Recorder and keep it nearby.")
            HStack(spacing: 8) {
                ProgressView().controlSize(.small)
                Text(message ?? "Waiting for this Recorder over Bluetooth…")
                    .foregroundStyle(.secondary)
            }
            Button("Cancel") { dismiss() }
                .keyboardShortcut(.cancelAction)
                .frame(maxWidth: .infinity, alignment: .trailing)
        }
        .padding(24)
        .frame(idealWidth: 430)
    }
}

/// Gives a nearby Recorder a Wi‑Fi network over Bluetooth, so it can sync.
struct WiFiSetupSheet: View {
    let setup: RecorderWiFiSetup
    /// Called with the Recorder's new address once it joined (or nil when unknown).
    let onJoined: (String?) -> Void
    @Environment(\.dismiss) private var dismiss
    @Environment(\.openURL) private var openURL
    @State private var choice = ""
    @State private var typedName = ""
    @State private var password = ""

    private static let other = "\u{0}other"

    private var typing: Bool { setup.nearbyNetworks.isEmpty || choice == Self.other }
    private var ssid: String { typing ? typedName : choice }

    /// NEC Aterm and similar routers name their 5 GHz network "…-a" and the
    /// 2.4 GHz one "…-g"; the Recorder only has a 2.4 GHz radio.
    private var bandHint: String? {
        let name = typedName.trimmingCharacters(in: .whitespaces)
        guard typing, name.lowercased().hasSuffix("-a") else { return nil }
        return "“-a” is usually the 5 GHz network. The Recorder needs 2.4 GHz — try “\(name.dropLast())g”."
    }

    var body: some View {
        Form {
            Section {
                if !setup.nearbyNetworks.isEmpty {
                    Picker("Network", selection: $choice) {
                        ForEach(setup.nearbyNetworks, id: \.self) { Text($0).tag($0) }
                        Divider()
                        Text("Other…").tag(Self.other)
                    }
                }
                if typing {
                    TextField("Network name", text: $typedName, prompt: Text("Wi‑Fi name"))
                }
                SecureField("Password", text: $password)
                // Only the Mac opens Wi‑Fi Settings from an app; on iPhone,
                // Settings › Wi‑Fi › ⓘ copies a known network's password.
                #if os(macOS)
                Button("Copy Password from Wi‑Fi Settings…", systemImage: "key") {
                    // Sandboxed apps can't read the System keychain; Wi‑Fi Settings can
                    // copy a known network's password (… → Copy Password) to paste here.
                    if let settings = URL(string: "x-apple.systempreferences:com.apple.wifi-settings-extension") {
                        openURL(settings)
                    }
                }
                .buttonStyle(.link)
                .help("In Wi‑Fi Settings, open the known network’s … menu, choose Copy Password, then paste it here. Routers often share one password for “-a” and “-g”.")
                #endif
                if let bandHint {
                    Label(bandHint, systemImage: "exclamationmark.triangle")
                        .foregroundStyle(.orange)
                }
            } header: {
                Text("Wi‑Fi for \(setup.recorderName)")
            } footer: {
                Text(footer).foregroundStyle(.secondary)
            }
            if let status = statusText {
                HStack(spacing: 8) {
                    if setup.isWorking { ProgressView().controlSize(.small) }
                    Text(status)
                }
                .foregroundStyle(isFailure ? Color.red : Color.secondary)
            }
            HStack {
                Spacer()
                Button("Cancel") { dismiss() }
                    .keyboardShortcut(.cancelAction)
                Button("Send to Recorder") { setup.send(ssid: ssid, password: password) }
                .keyboardShortcut(.defaultAction)
                .disabled(setup.isWorking || !setup.isConnected || setup.connectOpen != true
                          || RecorderWiFiSetup.validate(ssid: ssid, password: password) == nil)
            }
        }
        .formStyle(.grouped)
        .padding()
        .frame(width: 460)
        .onChange(of: setup.nearbyNetworks) { _, networks in
            if choice.isEmpty || (choice != Self.other && !networks.contains(choice)) {
                choice = networks.first ?? ""
            }
        }
        .onChange(of: setup.phase) { _, phase in
            if case .joined(let address) = phase {
                password = ""
                onJoined(address)
                dismiss()
            }
        }
    }

    private var footer: String {
        if setup.nearbyNetworks.isEmpty {
            return "The Recorder uses 2.4 GHz Wi-Fi. Ideas sends the password over encrypted Bluetooth."
        }
        return "Networks the Recorder can see, strongest first. Ideas sends the password over encrypted Bluetooth."
    }

    private var isFailure: Bool {
        if case .failed = setup.phase { true } else { false }
    }

    private var statusText: String? {
        switch setup.phase {
        case .idle, .joined: return nil
        case .connecting: return "Waiting for the Recorder over Bluetooth… Wake it if it’s asleep."
        case .ready:
            if let cableProblem = setup.cableProblem { return cableProblem }
            switch setup.connectOpen {
            case true?: return nil
            case false?: return "On the Recorder, open Settings → Connect to allow Wi-Fi changes."
            case nil: return "Checking the Recorder’s setup status…"
            }
        case .sending: return "Sending the network…"
        case .joining: return "The Recorder is joining “\(ssid)”…"
        case .failed(let message): return message
        }
    }
}
