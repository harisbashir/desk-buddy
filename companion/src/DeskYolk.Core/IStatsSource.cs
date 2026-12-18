using DeskYolk.Protocol;

namespace DeskYolk.Core;

/// <summary>Reads CPU, GPU and memory figures. Read is called once a second from one thread.</summary>
public interface IStatsSource : IDisposable
{
    PcStats Read();
}
