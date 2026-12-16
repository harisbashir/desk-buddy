using DeskBuddy.Core;
using DeskBuddy.Protocol;
using LibreHardwareMonitor.Hardware;

namespace DeskBuddy.Companion.Windows;

/// <summary>
/// CPU, GPU and memory figures from LibreHardwareMonitor. CPU temperature needs admin rights (and the
/// PawnIO driver); without them the sensor has no value and cpu_temp is left out.
/// </summary>
public sealed class LhmStatsSource : IStatsSource
{
    readonly Computer _pc = new() { IsCpuEnabled = true, IsGpuEnabled = true, IsMemoryEnabled = true };

    public LhmStatsSource() => _pc.Open();

    public PcStats Read()
    {
        IHardware? cpu = null, gpu = null, mem = null;
        foreach (var hw in _pc.Hardware)
        {
            hw.Update();
            switch (hw.HardwareType)
            {
                case HardwareType.Cpu: cpu ??= hw; break;
                case HardwareType.Memory: mem ??= hw; break;
                case HardwareType.GpuNvidia or HardwareType.GpuAmd:
                    if (gpu is null || gpu.HardwareType == HardwareType.GpuIntel) gpu = hw;
                    break;
                case HardwareType.GpuIntel: gpu ??= hw; break;
            }
        }

        float cpuLoad = Value(cpu, SensorType.Load, "CPU Total") ?? 0;
        float? cpuTemp = Value(cpu, SensorType.Temperature, "Core (Tctl/Tdie)") ?? Value(cpu, SensorType.Temperature, "CPU Package");
        float gpuLoad = Value(gpu, SensorType.Load, "GPU Core") ?? 0;
        float? gpuTemp = Value(gpu, SensorType.Temperature, "GPU Core");
        // Without the PawnIO driver LHM reports 0 °C rather than nothing: show "—", not "0°".
        if (cpuTemp is <= 0) cpuTemp = null;
        if (gpuTemp is <= 0) gpuTemp = null;
        float vramUsed = Value(gpu, SensorType.SmallData, "GPU Memory Used") ?? 0;
        float vramTotal = Value(gpu, SensorType.SmallData, "GPU Memory Total") ?? 0;
        // Memory sensors are in GB.
        float ramUsed = Value(mem, SensorType.Data, "Memory Used") ?? 0;
        float ramFree = Value(mem, SensorType.Data, "Memory Available") ?? 0;

        return new PcStats(cpuLoad, cpuTemp, gpuLoad, gpuTemp,
            (uint)MathF.Round(ramUsed * 1024), (uint)MathF.Round((ramUsed + ramFree) * 1024),
            (uint)MathF.Round(vramUsed), (uint)MathF.Round(vramTotal), gpu?.Name ?? "");
    }

    static float? Value(IHardware? hw, SensorType type, string name)
    {
        if (hw is null) return null;
        foreach (var s in hw.Sensors)
            if (s.SensorType == type && s.Name == name && s.Value is { } v && !float.IsNaN(v)) return v;
        return null;
    }

    public void Dispose() => _pc.Close();
}
