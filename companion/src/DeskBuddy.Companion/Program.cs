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

        using var mutex = new Mutex(initiallyOwned: true, MutexName, out bool first);
        if (!first) return;  // already in the tray
        Application.Run(new TrayApp());
    }

    static bool OtherInstanceRunning()
    {
        if (Mutex.TryOpenExisting(MutexName, out var m)) { m.Dispose(); return true; }
        return false;
    }
}
