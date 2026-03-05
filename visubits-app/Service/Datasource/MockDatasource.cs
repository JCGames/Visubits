using System.Collections.Concurrent;
using Visubits.Core;

namespace Visubits.Service.Datasource;

/// <summary>
/// Just a mock. No need to care about this.
/// </summary>
public class MockDatasource : IDatasource
{
    private ulong _lastTimestamp;

    public bool Connected { get; }
    public event Action<Sample>? OnSampleReceived;
    public event Action? OnEofReceived;

    public bool Acquire()
    {
        OnSampleReceived?.Invoke(new Sample
        {
            Bits = 0b1000000000000000,
            Timestamp = _lastTimestamp,
        });

        _lastTimestamp += 100;
        
        OnSampleReceived?.Invoke(new Sample
        {
            Bits = 0b1000000000000000,
            Timestamp = _lastTimestamp,
        });
        
        _lastTimestamp += 100;
        
        OnSampleReceived?.Invoke(new Sample
        {
            Bits = 0b0000000000000000,
            Timestamp = _lastTimestamp,
        });
        
        _lastTimestamp += 100;
        
        OnSampleReceived?.Invoke(new Sample
        {
            Bits = 0b0000000000000000,
            Timestamp = _lastTimestamp,
        });

        return true;
    }

    public bool ChangeSampleRate(uint sampleRate)
    {
        throw new NotImplementedException();
    }

    public bool ChangeSamples(ushort samples)
    {
        throw new NotImplementedException();
    }

    public bool UpdateConfiguration()
    {
        throw new NotImplementedException();
    }
}