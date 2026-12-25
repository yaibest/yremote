// The platform and the account (libyremote viewer/book.h, viewer/account.h), what this phone keeps, and the licences.
import RemoteScreen
import SwiftUI
import YRemoteEngine

struct SettingsPage: View {
    @EnvironmentObject private var book: Book
    @Environment(\.dismiss) private var dismiss
    @Environment(\.openURL) private var openURL
    @State private var address = ""
    @State private var name = ""
    @State private var password = ""
    @State private var clearing = false
    @State private var removing = false

    var body: some View {
        NavigationStack {
            Form {
                platform
                if !book.platform.id.isEmpty { account }
                Section {
                    Button(W.clearLocal, role: .destructive) { clearing = true }
                } footer: { Text(W.clearLocalD) }
                Section {
                    LabeledContent(W.version, value: Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "")
                    NavigationLink(W.licenses) { Licenses() }
                }
            }
            .textInputAutocapitalization(.never)
            .autocorrectionDisabled()
            .navigationTitle(W.settings)
            .navigationBarTitleDisplayMode(.inline)
            .toolbar { ToolbarItem(placement: .confirmationAction) { Button(W.done) { dismiss() }.accessibilityIdentifier("done") } }
            .confirmationDialog(W.clearLocal, isPresented: $clearing, titleVisibility: .visible) {
                Button(W.clear, role: .destructive) { book.clear() }
            } message: { Text(W.clearLocalD) }
            .confirmationDialog(W.platformRemove, isPresented: $removing, titleVisibility: .visible) {
                Button(W.platformRemove, role: .destructive) { book.removePlatform() }
            } message: { Text(W.platformRemoveD) }
            .onChange(of: book.account.url) { _, u in if let l = URL(string: u), !u.isEmpty { openURL(l) } }   // (the browser, once)
            .onDisappear { if book.account.linking { book.linkStop() } }
        }
    }

    private var platform: some View {
        Section {
            if book.platform.id.isEmpty || book.platform.busy {
                TextField(W.platformAddress, text: $address, prompt: Text(W.platformHint)).keyboardType(.URL).onSubmit { use() }.accessibilityIdentifier("platform-address")
                Button { use() } label: {
                    HStack { Text(book.platform.busy ? W.fetching : W.platformUse); if book.platform.busy { Spacer(); ProgressView() } }
                }
                .disabled(address.isEmpty || book.platform.busy).accessibilityIdentifier("platform-use")
                if book.platform.why != 0 { Text(platformWhy(book.platform)).font(.footnote).foregroundStyle(.red) }
            } else {
                LabeledContent(book.platform.name, value: book.platform.address)
                Button(W.platformRemove, role: .destructive) { removing = true }
            }
        } header: { Text(W.platform) } footer: { if book.platform.id.isEmpty { Text(W.platformD) } }
    }
    private func use() { book.usePlatform(address.trimmingCharacters(in: .whitespaces)) }

    private var account: some View {
        Section {
            let a = book.account
            if a.number != 0 {
                LabeledContent(W.account, value: a.login.isEmpty ? String(a.number) : a.login).accessibilityIdentifier("account")
                Button(W.logout, role: .destructive) { book.logout() }
            } else if a.linking {
                HStack { ProgressView(); Text(a.code.isEmpty ? W.loggingIn : W.loginLinkD(a.code)).padding(.leading, 6) }
                if let l = URL(string: a.url), !a.url.isEmpty { Button(W.loginLinkOpen) { openURL(l) } }
                Button(W.cancel) { book.linkStop() }
            } else {
                Button(W.loginLink) { book.link() }.disabled(a.busy).accessibilityIdentifier("login-link")
                TextField(W.loginName, text: $name).textContentType(.username).accessibilityIdentifier("login-name")
                SecureField(W.loginPassword, text: $password).textContentType(.password).onSubmit { login() }.accessibilityIdentifier("login-password")
                Button { login() } label: { HStack { Text(a.busy ? W.loggingIn : W.login); if a.busy { Spacer(); ProgressView() } } }
                    .disabled(a.busy || name.isEmpty || password.isEmpty).accessibilityIdentifier("login")
                if a.why != 0 { Text(a.text.isEmpty ? W.loginFailed : a.text).font(.footnote).foregroundStyle(.red) }
            }
        } header: { Text(W.account) } footer: { if book.account.number == 0 { Text(W.accountD) } }
    }
    private func login() { book.login(name.trimmingCharacters(in: .whitespaces), password); password = "" }
}

struct Licenses: View {
    private static let lines = (Bundle.main.url(forResource: "THIRD-PARTY-LICENSES", withExtension: "txt").flatMap { try? String(contentsOf: $0, encoding: .utf8) } ?? "")
        .components(separatedBy: "\n")
    var body: some View {
        ScrollView {
            LazyVStack(alignment: .leading, spacing: 0) {     // (in lines: one Text of thousands is slow to lay out)
                ForEach(Array(Self.lines.enumerated()), id: \.offset) { _, l in Text(l.isEmpty ? " " : l).font(.system(size: 11, design: .monospaced)) }
            }
            .padding(12)
        }
        .navigationTitle(W.licenses).navigationBarTitleDisplayMode(.inline)
    }
}
