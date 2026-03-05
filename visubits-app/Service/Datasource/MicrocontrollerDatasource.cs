using System.IO.Ports;
using Microsoft.Extensions.Logging;
using Visubits.Core;

namespace Visubits.Service.Datasource;

public class MicrocontrollerDatasource : IDatasource, IDisposable
{
    // for sending
    private const byte PingByte = 0;
    private const byte AcquireByte = 0b00000001;
    private const byte FreqRequestByte = 0b00000010;
    private const byte SampleRequestByte = 0b00000011;
    private const byte UpdateConfigurationByte = 0b00000100;
    
    // for receiving
    private const byte AcknowledgementByte = 0b11000001;
    private const byte EofByte = 0b11000000;
    private const byte ErrByte = 0b11000010;
    private const byte MsgByte = 0b11000011; // this is so the microcontroller can send messages
    private const byte FirstByteOfPacket = 0b00000000;
    private const byte SecondByteOfPacket = 0b01000000;
    private const byte ThirdByteOfPacket = 0b10000000;
    private const byte WhichPartitionMask = 0b11000000;
    
    public event Action<Sample>? OnSampleReceived;
    public event Action? OnEofReceived;
    
    private readonly SerialPort _serialPort;
    private readonly ILogger<MicrocontrollerDatasource> _logger;
    private readonly Config _config;
    
    private ulong _timestamp;
    private readonly byte?[] _sampleBuffer = new byte?[2];
    private readonly Thread _receiveDataThread;
    private bool _isReceiveDataThreadRunning;

    private bool _isConnecting;
    private bool _receivedEofFlag;
    private bool _receivedErrFlag;
    private bool _receivedAcknowledgedFlag;
    
    public bool Connected { get; private set; }

    public MicrocontrollerDatasource(ILogger<MicrocontrollerDatasource> logger, Config config)
    {
        _logger = logger;
        _config = config;
        
        _serialPort = new SerialPort();
        _serialPort.BaudRate = 921600;
        _serialPort.NewLine = "\0";
        
        _receiveDataThread = new Thread(ReceiveDataThread)
        {
            IsBackground = true
        };
        _isReceiveDataThreadRunning = true;
        _receiveDataThread.Start();
    }
    
    /// <summary>
    /// Pings all available COM ports and connects to the port that acknowledges the ping.<br/>
    /// Then sends configuration updates to the microcontroller.
    /// </summary>
    public async Task AutoConnectToDevice()
    {
        _isConnecting = true;

        if (_serialPort.IsOpen)
        {
            _isConnecting = false;
            return;
        }
        
        await Task.Run(() =>
        {
            // search all of the available COM ports
            foreach (var portName in SerialPort.GetPortNames())
            {
                _serialPort.PortName = portName;

                try
                {
                    _serialPort.Open();
                }
                catch (Exception ex)
                {
                    _logger.LogError("Failed to open port: {PortName}, {Exception}", portName, ex);
                }

                // if the port is opened we should try to ping it
                if (_serialPort.IsOpen)
                {
                    _serialPort.BaseStream.Flush();
                    
                    // ping the COM port
                    var acknowledged = RequireAcknowledgement(() =>
                    {
                        _serialPort.Write([PingByte], 0, 1);
                        _logger.LogInformation("Pinging {PortName}.", portName);
                    }, nameof(AutoConnectToDevice), TimeSpan.FromMilliseconds(100));
                    
                    // if the acknowledgement is received
                    // count us as connected to the port
                    // and keep the serial port connection
                    // opened
                    if (acknowledged)
                    {
                        _logger.LogInformation("Auto connected to {PortName}.", portName);
                        Connected = true;
                        return;
                    }
                }
            
                _serialPort.Close();
            }

            _logger.LogWarning("Unable to auto connect.");
        });
        
        _isConnecting = false;

        // if we successfully connected
        // we should configure all of
        // our defaults from our config
        // file
        if (Connected)
        {
            ChangeSampleRate(_config.SampleRate);
            ChangeSamples(_config.Samples);
            UpdateConfiguration();
        }
    }

    /// <summary>
    /// Disconnects from the microcontroller.
    /// </summary>
    public void Disconnect()
    {
        if (!_serialPort.IsOpen) return;
        
        _serialPort.Close();
        Connected = false;
        
        _logger.LogInformation("Connection was closed.");
    }
    
    /// <summary>
    /// Asks the microcontroller to start acquiring samples.
    /// </summary>
    /// <returns></returns>
    public bool Acquire()
    {
        if (_isConnecting || !_serialPort.IsOpen) return false;

        _timestamp = 0;
        
        return RequireAcknowledgement(() =>
        {
            _serialPort.Write([ AcquireByte ], 0, 1);
        }, nameof(Acquire));
    }

    /// <summary>
    /// Asks the microcontroller to change its sample rate.
    /// </summary>
    /// <param name="sampleRate"></param>
    /// <returns></returns>
    public bool ChangeSampleRate(uint sampleRate)
    {
        if (_isConnecting || !_serialPort.IsOpen) return false;
        
        return RequireAcknowledgement(() =>
        {
            _serialPort.Write([ 
                FreqRequestByte, 
                (byte)(sampleRate & 255),
                (byte)((sampleRate >> 8) & 255), 
                (byte)((sampleRate >> 16) & 255), 
                (byte)((sampleRate >> 24) & 255) ], 0, 5);
        }, nameof(ChangeSampleRate));
    }

    /// <summary>
    /// Asks the microcontroller to change its number of samples.
    /// </summary>
    /// <param name="samples"></param>
    /// <returns></returns>
    public bool ChangeSamples(ushort samples)
    {
        if (_isConnecting || !_serialPort.IsOpen) return false;
        
        return RequireAcknowledgement(() =>
        {
            _serialPort.Write([ 
                SampleRequestByte, 
                (byte)(samples & 255),
                (byte)((samples >> 8) & 255) ], 0, 3);
        }, nameof(ChangeSamples));
    }

    /// <summary>
    /// Asks the microcontroller to apply the
    /// configuration changes that have been made.
    /// </summary>
    /// <returns></returns>
    public bool UpdateConfiguration()
    {
        if (_isConnecting || !_serialPort.IsOpen) return false;

        return RequireAcknowledgement(() =>
        {
            _serialPort.Write([UpdateConfigurationByte], 0, 1);
        }, nameof(ChangeSamples));
    }
    
    /// <summary>
    /// Continuously watches for data from the microcontroller
    /// and runs until the application is closed.
    /// </summary>
    private void ReceiveDataThread()
    {
        try
        {
            while (_isReceiveDataThreadRunning)
            {
                // waits for data to come in on the serial port
                if (!_serialPort.IsOpen || _serialPort.BytesToRead <= 0)
                {
                    SpinWait.SpinUntil(() => _serialPort is { IsOpen: true, BytesToRead: > 0 }, TimeSpan.FromSeconds(1));
                    continue;
                }

                var received = (byte)_serialPort.ReadByte();

                switch (received)
                {
                    case AcknowledgementByte: _receivedAcknowledgedFlag = true;
                        _logger.LogInformation("Received Acknowledgement.");
                        continue;
                    case EofByte: _receivedEofFlag = true;
                        OnEofReceived?.Invoke();
                        _logger.LogInformation("Received EOF.");
                        continue;
                    case ErrByte:
                        _logger.LogError("The microcontroller raised an error.");
                        _receivedErrFlag = true;
                        continue;
                    case MsgByte:
                    {
                        var line = _serialPort.ReadLine();
                        _logger.LogInformation("Msg: {Line}", line);
                    }
                        continue;
                }

                // build bit timestamp packets
                switch (received & WhichPartitionMask)
                {
                    case FirstByteOfPacket:
                        _sampleBuffer[0] = received;
                        break;
                    case SecondByteOfPacket:
                        _sampleBuffer[1] = received;
                        break;
                    case ThirdByteOfPacket:
                        if (_sampleBuffer[0] is not null && _sampleBuffer[1] is not null)
                        {
                            // remove the top two bytes from each packet
                            var first = (_sampleBuffer[0] ?? 0) & 0b00111111;
                            var second = (_sampleBuffer[1] ?? 0) & 0b00111111;
                            received &= 0b00001111;
                            
                            OnSampleReceived?.Invoke(new Sample
                            {
                                Bits = (ushort)((first << 10) | (second << 4) | received),
                                Timestamp = Interlocked.Read(ref _timestamp)
                            });

                            Interlocked.Increment(ref _timestamp);
                        }

                        _sampleBuffer[0] = null;
                        _sampleBuffer[1] = null;
                        break;
                }
            }
        }
        catch (Exception ex)
        {
            _logger.LogError("An exception occured in the receive data thread: {Exception}", ex);
        }
    }

    /// <summary>
    /// Causes the thread to block until an acknowledgement is received.
    /// If no acknowledgement is received, logs and error.
    /// </summary>
    /// <param name="action"></param>
    /// <param name="methodName"></param>
    /// <param name="timeout"></param>
    private bool RequireAcknowledgement(Action action, string methodName, TimeSpan? timeout = null)
    {
        _receivedAcknowledgedFlag = false;
        action();
        SpinWait.SpinUntil(() => _receivedAcknowledgedFlag, timeout ?? TimeSpan.FromSeconds(1));

        if (_receivedAcknowledgedFlag) return true;
        _logger.LogError("Failed to receive an acknowledgement in {MethodName}.", methodName);
        return false;
    }

    public void Dispose()
    {
        _serialPort.Dispose();
        _isReceiveDataThreadRunning = false;
        _receiveDataThread.Join();
    }
}