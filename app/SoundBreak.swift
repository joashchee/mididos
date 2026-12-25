// When the system takes the sound away (a call, an alarm, Siri, another app) and gives it back: what to do when starting it again does not work.
struct SoundBreak {
    enum Next: Equatable { case wait, again, tell }
    static let pause = 0.5, most = 6                        // just after a call the system may still say no: tried for three seconds
    private(set) var held = false                           // taken away, and not given back yet
    private var tries = 0
    mutating func began() { held = true; tries = 0 }
    mutating func ended() { held = false; tries = 0 }       // also when the sound runs again, however it came to
    /// Held, or with the app at the back, it waits for the end of the break or for the app to come to the front: nothing a person need be told.
    mutating func failed(front: Bool) -> Next {
        if held || !front { return .wait }
        tries += 1
        if tries < Self.most { return .again }
        tries = 0; return .tell
    }
}
