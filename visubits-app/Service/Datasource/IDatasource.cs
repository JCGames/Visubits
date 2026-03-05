using Visubits.Core;

namespace Visubits.Service.Datasource;

public interface IDatasource
{
    public bool Connected { get; }
    public event Action<Sample>? OnSampleReceived;
    public event Action? OnEofReceived;
    public bool Acquire();
    public bool ChangeSampleRate(uint sampleRate);
    public bool ChangeSamples(ushort samples);
    public bool UpdateConfiguration();
}