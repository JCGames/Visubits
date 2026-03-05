using System.Collections.Immutable;
using Visubits.Core;
using Visubits.Service.Datasource;

namespace Visubits.Service;

/// <summary>
/// This service keeps track of our received samples.
/// </summary>
public class VisubitsService
{
    private readonly IDatasource _datasource;
    private readonly List<Sample> _samples = [];
    public bool Connected => _datasource.Connected;
    private bool _isAcquiring;
    
    public VisubitsService(IDatasource datasource)
    {
        _datasource = datasource;
        _datasource.OnSampleReceived += OnSampleReceived;
        _datasource.OnEofReceived += () => _isAcquiring = false;
    }
    
    /// <summary>
    /// Pings all available COM ports and connects to the port that acknowledges the ping.<br/>
    /// Then sends configuration updates to the microcontroller.
    /// </summary>
    public async Task AutoConnectToDevice()
    {
        if (_datasource is MicrocontrollerDatasource microcontrollerDatasource)
        {
            await microcontrollerDatasource.AutoConnectToDevice();
        }
    }
    
    /// <summary>
    /// Asks the microcontroller to start acquiring samples.
    /// </summary>
    /// <returns></returns>
    public void Acquire()
    {
        if (!Connected || _isAcquiring)
        {
            return;
        }
        
        _isAcquiring = true;
        _samples.Clear();
        _datasource.Acquire();
    }

    /// <summary>
    /// Gets a snapshot of the samples acquired so far.
    /// </summary>
    /// <returns></returns>
    public ImmutableList<Sample> GetSamplesSnapshot()
    {
        var count = _samples.Count;
        var samples = new List<Sample>();

        // this was done to ensure that
        // while pulling snapshots we
        // don't cause problems with our
        // multithreading
        for (var i = 0; i < count; i++)
        {
            if (i > _samples.Count - 1) break;
            samples.Add(_samples[i]);
        }
        
        return samples.ToImmutableList();
    }

    /// <summary>
    /// Disconnects from the microcontroller.
    /// </summary>
    public void Disconnect() => (_datasource as MicrocontrollerDatasource)?.Disconnect();
    
    private void OnSampleReceived(Sample sample) => _samples.Add(sample);
}