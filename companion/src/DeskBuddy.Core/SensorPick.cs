namespace DeskBuddy.Core;

/// <summary>Chooses which hardware sensors the PC stats come from. Kept free of LibreHardwareMonitor so it can be tested.</summary>
public static class SensorPick
{
    /// <summary>
    /// Index of the physical-memory device. LibreHardwareMonitor also lists "Virtual Memory" (the commit charge,
    /// RAM plus page file) with the same sensor names, which reads well above Task Manager's memory figure.
    /// </summary>
    public static int? PhysicalMemory(IReadOnlyList<string> memoryNames)
    {
        for (int i = 0; i < memoryNames.Count; i++)
            if (memoryNames[i] == "Total Memory") return i;
        for (int i = 0; i < memoryNames.Count; i++)
            if (!memoryNames[i].Contains("Virtual", StringComparison.OrdinalIgnoreCase)) return i;
        return null;
    }

    /// <summary>
    /// The CPU fan among the motherboard's fans, in RPM: the first one named CPU with a reading, else the first
    /// fan that is spinning (generic Super I/O chips number their fans instead of naming them).
    /// </summary>
    public static float? CpuFan(IEnumerable<(string Name, float? Rpm)> boardFans)
    {
        var fans = boardFans.Where(f => f.Rpm is { } v && !float.IsNaN(v)).ToList();
        foreach (var f in fans)
            if (f.Name.Contains("CPU", StringComparison.OrdinalIgnoreCase)) return f.Rpm;
        foreach (var f in fans)
            if (f.Rpm > 0) return f.Rpm;
        return null;
    }

    /// <summary>The graphics card's fastest fan, in RPM. 0 means its fans are stopped (idle zero-RPM mode).</summary>
    public static float? GpuFan(IEnumerable<(string Name, float? Rpm)> gpuFans)
    {
        float? best = null;
        foreach (var (_, rpm) in gpuFans)
            if (rpm is { } v && !float.IsNaN(v) && (best is null || v > best)) best = v;
        return best;
    }
}
