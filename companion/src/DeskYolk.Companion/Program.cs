namespace DeskYolk.Companion;

static class Program
{
    const string MutexName = @"Local\DeskYolk.Companion";
    const string LegacyMutexName = @"Local\DeskBuddy.Companion";  // the app before it was renamed

    [STAThread]
    static void Main(string[] args)
    {
        ApplicationConfiguration.Initialize();
        bool dev = args.Contains("--no-install");
        if (!dev && !Install.EnsureInstalled(OtherInstanceRunning, args.Contains("--restarting"))) return;
        if (!dev && !Install.ApplyPendingUpdate()) return;
        // Ask for admin rights (CPU temperature, fans). Refused: carry on without them.
        if (!dev && Windows.Elevation.RelaunchElevated(args)) return;

        Mutex mutex;
        bool first;
        try { mutex = new Mutex(initiallyOwned: true, MutexName, out first); }
        catch (UnauthorizedAccessException) { return; }  // a copy running as admin owns it: already in the tray
        using var _ = mutex;
        // After a self-update the old version is still quitting: give it a few seconds to let go.
        if (!first && !(args.Contains("--restarting") && TakeOver(mutex))) return;  // already in the tray
        Application.Run(new TrayApp());
    }

    static bool TakeOver(Mutex mutex)
    {
        try { return mutex.WaitOne(TimeSpan.FromSeconds(15)); }
        catch (AbandonedMutexException) { return true; }  // the old process exited without releasing it: ours now
    }

    static bool OtherInstanceRunning()
    {
        try
        {
            foreach (var name in new[] { MutexName, LegacyMutexName })
                if (Mutex.TryOpenExisting(name, out var m)) { m.Dispose(); return true; }
            return false;
        }
        catch (UnauthorizedAccessException) { return true; }  // held by a copy running as admin
    }
}
