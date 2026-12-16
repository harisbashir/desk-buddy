namespace DeskBuddy.Companion;

static class Program
{
    const string MutexName = @"Local\DeskBuddy.Companion";

    [STAThread]
    static void Main(string[] args)
    {
        ApplicationConfiguration.Initialize();
        bool dev = args.Contains("--no-install");
        if (!dev && !Install.EnsureInstalled(OtherInstanceRunning)) return;
        if (!dev && !Install.ApplyPendingUpdate()) return;

        using var mutex = new Mutex(initiallyOwned: true, MutexName, out bool first);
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
        if (Mutex.TryOpenExisting(MutexName, out var m)) { m.Dispose(); return true; }
        return false;
    }
}
