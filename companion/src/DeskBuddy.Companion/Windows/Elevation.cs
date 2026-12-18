using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Security.Principal;
using Microsoft.Win32;

namespace DeskBuddy.Companion.Windows;

/// <summary>
/// Admin rights, which LibreHardwareMonitor needs (with the PawnIO driver) for CPU temperature and motherboard fans.
/// Desk Buddy asks for them with a UAC prompt each time it starts and keeps working without them if refused.
/// </summary>
static class Elevation
{
    public static bool IsElevated { get; } = Check();

    static bool Check()
    {
        using var id = WindowsIdentity.GetCurrent();
        return new WindowsPrincipal(id).IsInRole(WindowsBuiltInRole.Administrator);
    }

    /// <summary>True when PawnIO, the driver LibreHardwareMonitor reads CPU and motherboard sensors through, is installed.</summary>
    public static bool PawnIoInstalled()
    {
        try
        {
            using var key = Registry.LocalMachine.OpenSubKey(@"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\PawnIO");
            return key is not null;
        }
        catch (Exception) { return false; }
    }

    /// <summary>
    /// Starts this exe again elevated, through the UAC prompt. True when the elevated copy is starting and this
    /// process should exit; false when already elevated or the prompt was refused.
    /// </summary>
    public static bool RelaunchElevated(string[] args)
    {
        if (IsElevated || Environment.ProcessPath is not { } exe) return false;
        try
        {
            Process.Start(new ProcessStartInfo(exe)
            {
                UseShellExecute = true, Verb = "runas",
                Arguments = string.Join(' ', args.Select(a => a.Contains(' ') ? $"\"{a}\"" : a)),
            })?.Dispose();
            return true;
        }
        catch (Win32Exception) { return false; }  // 1223: the user chose No
    }

    /// <summary>
    /// Opens a file, program or URI as the signed-in user without admin rights, even from this elevated process,
    /// by asking Explorer's desktop to open it. Null when that isn't possible (Explorer not running); the caller
    /// then falls back to opening it directly.
    /// </summary>
    public static bool? ShellExecuteAsUser(string target, string args)
    {
        if (!IsElevated) return null;
        try
        {
            var shellWindows = (IShellWindows)Activator.CreateInstance(Type.GetTypeFromCLSID(CLSID_ShellWindows)!)!;
            object loc = CSIDL_DESKTOP, empty = new();
            var browser = (IServiceProvider)shellWindows.FindWindowSW(ref loc, ref empty, SWC_DESKTOP, out _, SWFO_NEEDDISPATCH);
            var sid = SID_STopLevelBrowser;
            var iid = typeof(IShellBrowser).GUID;
            var shellBrowser = (IShellBrowser)browser.QueryService(ref sid, ref iid);
            shellBrowser.QueryActiveShellView(out var view);
            var iidDispatch = IID_IDispatch;
            dynamic folderView = view.GetItemObject(SVGIO_BACKGROUND, ref iidDispatch);
            dynamic shell = folderView.Application;
            shell.ShellExecute(target, args, "", "open", 1 /* SW_SHOWNORMAL */);
            return true;
        }
        catch (Exception) { return null; }
    }

    static readonly Guid CLSID_ShellWindows = new("9BA05972-F6A8-11CF-A442-00A0C90A8F39");
    static readonly Guid SID_STopLevelBrowser = new("4C96BE40-915C-11CF-99D3-00AA004AE837");
    static readonly Guid IID_IDispatch = new("00020400-0000-0000-C000-000000000046");
    const int CSIDL_DESKTOP = 0, SWC_DESKTOP = 8, SWFO_NEEDDISPATCH = 1;
    const uint SVGIO_BACKGROUND = 0;

    [ComImport, Guid("85CB6900-4D95-11CF-960C-0080C7F4EE85"), InterfaceType(ComInterfaceType.InterfaceIsIDispatch)]
    interface IShellWindows
    {
        [DispId(1610743816)]
        [return: MarshalAs(UnmanagedType.IDispatch)]
        object FindWindowSW([MarshalAs(UnmanagedType.Struct)] ref object pvarloc, [MarshalAs(UnmanagedType.Struct)] ref object pvarlocRoot,
            int swClass, out int pHWND, int swfwOptions);
    }

    [ComImport, Guid("6D5140C1-7436-11CE-8034-00AA006009FA"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IServiceProvider
    {
        [return: MarshalAs(UnmanagedType.IUnknown)]
        object QueryService(ref Guid guidService, ref Guid riid);
    }

    [ComImport, Guid("000214E2-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IShellBrowser
    {
        void GetWindow(out IntPtr phwnd);
        void ContextSensitiveHelp(bool fEnterMode);
        void InsertMenusSB(IntPtr hmenuShared, IntPtr lpMenuWidths);
        void SetMenuSB(IntPtr hmenuShared, IntPtr holemenuRes, IntPtr hwndActiveObject);
        void RemoveMenusSB(IntPtr hmenuShared);
        void SetStatusTextSB(IntPtr pszStatusText);
        void EnableModelessSB(bool fEnable);
        void TranslateAcceleratorSB(IntPtr pmsg, ushort wID);
        void BrowseObject(IntPtr pidl, uint wFlags);
        void GetViewStateStream(uint grfMode, out IntPtr ppStrm);
        void GetControlWindow(uint id, out IntPtr phwnd);
        void SendControlMsg(uint id, uint uMsg, IntPtr wParam, IntPtr lParam, out IntPtr pret);
        void QueryActiveShellView(out IShellView ppshv);
    }

    [ComImport, Guid("000214E3-0000-0000-C000-000000000046"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IShellView
    {
        void GetWindow(out IntPtr phwnd);
        void ContextSensitiveHelp(bool fEnterMode);
        void TranslateAccelerator(IntPtr pmsg);
        void EnableModeless(bool fEnable);
        void UIActivate(uint uState);
        void Refresh();
        void CreateViewWindow(IntPtr psvPrevious, IntPtr pfs, IntPtr psb, IntPtr prcView, out IntPtr phWnd);
        void DestroyViewWindow();
        void GetCurrentInfo(IntPtr pfs);
        void AddPropertySheetPages(uint dwReserved, IntPtr pfn, IntPtr lparam);
        void SaveViewState();
        void SelectItem(IntPtr pidlItem, uint uFlags);
        [return: MarshalAs(UnmanagedType.IUnknown)]
        object GetItemObject(uint uItem, ref Guid riid);
    }
}
