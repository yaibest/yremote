// A computer reached for the first time: its number and the temporary code, or its address and direct key.
import RemoteScreen
import SwiftUI
import YRemoteEngine

struct ConnectSheet: View {
    @EnvironmentObject private var book: Book
    @EnvironmentObject private var router: Router
    @Environment(\.dismiss) private var dismiss
    let tool: Tool, look: Bool
    @State var target: String
    @State private var secret = ""
    @State private var password = ""
    @State private var remember = false
    @State private var bad = false
    private enum Field { case target, secret, password }
    @FocusState private var focus: Field?

    private var checked: String? { Book.target(target) }
    private var number: Bool { checked.map { yr_target_number($0) } ?? !target.contains { !$0.isNumber && $0 != " " } }
    private var paired: Bool { checked.flatMap { book.computer($0) }?.paired ?? false }

    var body: some View {
        NavigationStack {
            Form {
                Section {
                    TextField(W.target, text: $target, prompt: Text(W.targetHint)).keyboardType(.numbersAndPunctuation).focused($focus, equals: .target)
                        .accessibilityIdentifier("target").onSubmit { focus = .secret }
                } header: { Text(W.target) } footer: { if bad { Text(W.targetBad).foregroundStyle(.red) } }
                Section {
                    if number { TextField(W.code, text: $secret).font(.body.monospaced()).focused($focus, equals: .secret).accessibilityIdentifier("secret") }
                    else { SecureField(W.key, text: $secret).textContentType(.oneTimeCode).focused($focus, equals: .secret).accessibilityIdentifier("secret") }
                } header: { Text(number ? W.code : W.key) } footer: { Text(number ? (paired ? W.codeSaved : W.codeNote) : W.keyNote) }
                Section {
                    SecureField(W.password, text: $password).textContentType(.oneTimeCode).focused($focus, equals: .password).accessibilityIdentifier("password")
                    if !number || !password.isEmpty { Toggle(W.remember, isOn: $remember) }
                } header: { Text(W.password) } footer: { Text(W.passwordNote) }
                if number, book.platform.id.isEmpty {
                    Button(W.platformNeed) { router.sheet = .settings }
                }
            }
            .textInputAutocapitalization(.never)
            .autocorrectionDisabled()
            .onSubmit { go() }
            .navigationTitle(W.newConnection)
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) { Button(W.cancel) { dismiss() } }
                ToolbarItem(placement: .confirmationAction) { Button(W.connect) { go() }.disabled(target.isEmpty).accessibilityIdentifier("connect") }
            }
            .onAppear { focus = target.isEmpty ? .target : .secret }
            .onChange(of: target) { _, _ in bad = false }
        }
    }

    private func go() {
        guard let t = checked else { bad = true; focus = .target; return }
        if number, book.platform.id.isEmpty { router.sheet = .settings; return }
        // (a code is read out in groups)
        let s = number ? secret.filter { !$0.isWhitespace } : secret.trimmingCharacters(in: .whitespaces)
        if !number, s.isEmpty, Secrets.get(.key, t).isEmpty { focus = .secret; return }
        if number, s.isEmpty, !paired { focus = .secret; return }
        let c = Connection(book, target: t, name: book.computer(t)?.name ?? (number ? numberText(UInt64(t) ?? 0) : t), secret: s, password: password,
                           rememberKey: remember && !number, rememberPassword: remember && !password.isEmpty, tool: tool, look: look)
        // (fields that go away with something in them: the system offers to save it as a login, over the picture)
        focus = nil; secret = ""; password = ""
        DispatchQueue.main.async { router.go(c) }
    }
}
