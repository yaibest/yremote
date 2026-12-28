// One computer's page: everything that can be done with it, in sight.
import RemoteScreen
import SwiftUI
import YRemoteEngine

struct ComputerPage: View {
    @EnvironmentObject private var book: Book
    @EnvironmentObject private var router: Router
    @Environment(\.dismiss) private var dismiss
    let computer: Computer, rename: (Computer) -> Void
    @State private var creds = false
    private var c: Computer { computer }

    var body: some View {
        List {
            Section {
                VStack(spacing: 8) {
                    Image(systemName: c.icon).font(.system(size: 54, weight: .light)).foregroundStyle(c.online == YR_ON_NO ? Color.secondary : .accentColor).frame(height: 70)
                    Text(c.name).font(.title2.weight(.semibold)).multilineTextAlignment(.center)
                    if c.online != 0 { Online(computer: c) }
                    Button { router.open(c) } label: { Text(W.enter).font(.headline).frame(maxWidth: .infinity).padding(.vertical, 6) }
                        .buttonStyle(.borderedProminent).padding(.top, 10).accessibilityIdentifier("enter")
                    HStack(spacing: 10) {
                        way(W.lookOnly, "eye") { router.open(c, look: true) }
                        way(W.openFiles, "folder") { router.open(c, .files) }
                        way(W.openTerm, "terminal") { router.open(c, .terminal) }
                    }
                }
                .frame(maxWidth: 460).frame(maxWidth: .infinity).padding(.vertical, 6)
            }
            .listRowBackground(Color.clear).listRowInsets(EdgeInsets()).listRowSeparator(.hidden)
            Section {
                LabeledContent(c.isNumber ? W.number : W.address, value: c.isNumber ? UInt64(c.target).map(numberText) ?? c.target : c.target)
                if let s = c.system { LabeledContent(W.system, value: s) }
                if let l = c.last { LabeledContent(W.last, value: l.formatted(date: .abbreviated, time: .shortened)) }
            }
            Section {
                Button(c.saved ? W.starRemove : W.starAdd, systemImage: c.saved ? "star.slash" : "star") { if !book.save(c, !c.saved) { router.say = W.cardsFull } }
                Button(W.rename, systemImage: "pencil") { rename(c) }
                Button(W.copyTarget, systemImage: "doc.on.doc") { UIPasteboard.general.string = c.target }
                if creds { Button(W.forgetCreds, systemImage: "key.slash") { Secrets.forget(c.target); creds = false } }
            }
            if c.group != 2 {
                Section { Button(W.forget, systemImage: "trash", role: .destructive) { dismiss(); book.forget(c.target) } }
            }
        }
        .navigationTitle(c.name).navigationBarTitleDisplayMode(.inline)
        .onAppear { look() }
        .onChange(of: c.target) { _, _ in look() }
    }
    private func look() { creds = !Secrets.get(.key, c.target).isEmpty || !Secrets.get(.password, c.target).isEmpty }

    private func way(_ t: String, _ icon: String, act: @escaping () -> Void) -> some View {
        Button(action: act) {
            VStack(spacing: 6) { Image(systemName: icon).font(.title3).frame(height: 26); Text(t).font(.footnote) }.frame(maxWidth: .infinity).padding(.vertical, 6)
        }
        .buttonStyle(.bordered)
    }
}
