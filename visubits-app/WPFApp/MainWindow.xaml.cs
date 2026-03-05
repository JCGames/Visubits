using System.Windows;
using System.Windows.Input;
using System.Windows.Media;
using Microsoft.Extensions.Configuration;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging;
using Visubits.Core;
using Visubits.Service;
using Visubits.WPFApp.Windows;

namespace Visubits.WPFApp;

/// <summary>
/// Interaction logic for MainWindow.xaml
/// </summary>
public partial class MainWindow : Window
{
    private readonly VisubitsService _service;
    private readonly ILogger<MainWindow> _logger;
    private readonly Config _config;

    private bool _isConnecting;
    
    public MainWindow(VisubitsService service, ILogger<MainWindow> logger, Config config)
    {
        InitializeComponent();
        
        _service = service;
        _logger = logger;
        _config = config;
        
        _logger.LogInformation("Started application.");

        Timeline.GlobalTimeSpan = _config.Samples;
        Timeline.CameraRatioChanged += ratio =>
        {
            Dispatcher.Invoke(() =>
            {
                ZoomNumberTextBox.SetValue(ratio * 100);
            });
        };
        ZoomNumberTextBox.SetValue(Timeline.CameraTimeSpan / (double)Timeline.GlobalTimeSpan * 100);
        
        AutoConnectToDevice();
    }

    protected override void OnKeyDown(KeyEventArgs e)
    {
        if ((Keyboard.Modifiers & ModifierKeys.Control) != 0)
        {
            if (e.Key == Key.A)
            {
                _service.Acquire();
                e.Handled = true;
            }
            else if (e.Key == Key.C)
            {
                AutoConnectToDevice();
                e.Handled = true;
            }
            else if (e.Key == Key.D)
            {
                Disconnected();
                e.Handled = true;
            }
            else if (e.Key == Key.O)
            {
                OpenSettings();
                e.Handled = true;
            }
            else if (e.Key == Key.OemPlus)
            {
                Timeline.ChangeCameraFov(-100);
                e.Handled = true;
            }
            else if (e.Key == Key.OemMinus)
            {
                Timeline.ChangeCameraFov(100);
                e.Handled = true;
            }
            else if (e.Key == Key.V)
            {
                Timeline.CenterCamera();
                Timeline.CameraTimeSpan = Timeline.GlobalTimeSpan;
                e.Handled = true;
            }
            else if (e.Key == Key.OemOpenBrackets)
            {
                Timeline.CameraPositionX -= 100;
                e.Handled = true;
            }
            else if (e.Key == Key.OemCloseBrackets)
            {
                Timeline.CameraPositionX += 100;
                e.Handled = true;
            }
        }
    }

    private void AcquireButton_OnClick(object sender, RoutedEventArgs e) => _service.Acquire();

    private void SettingsMenuItem_OnClick(object sender, RoutedEventArgs e)
    {
        OpenSettings();
    }

    private void ConnectMenuItem_OnClick(object sender, RoutedEventArgs e) => AutoConnectToDevice();

    private void DisconnectMenuItem_OnClick(object sender, RoutedEventArgs e)
    {
        Disconnected();
    }
    
    private void ZoomNumberTextBox_OnNumberChanged(double value)
    {
        var ratio = value / 100;
        Timeline.CameraTimeSpan = (uint)(Timeline.GlobalTimeSpan * ratio);
    }
    
    /// <summary>
    /// Auto connects the microcontroller asynchronously.
    /// </summary>
    private async void AutoConnectToDevice()
    {
        try
        {
            if (_isConnecting) return;
            _isConnecting = true;

            Dispatcher.Invoke(() =>
            {
                StatusLabel.Foreground = Brushes.Gray;
                StatusLabel.Content = "Connecting...";
            });

            await _service.AutoConnectToDevice();

            Dispatcher.Invoke(() =>
            {
                if (_service.Connected)
                {
                    StatusLabel.Foreground = Brushes.Green;
                    StatusLabel.Content = "Connected";
                }
                else
                {
                    StatusLabel.Foreground = Brushes.Red;
                    StatusLabel.Content = "Not Connected";
                }
            });
        }
        catch (Exception ex)
        {
            _logger.LogError("Failed to auto connect: {Exception}", ex);
        }
        finally
        {
            _isConnecting = false;
        }
    }

    private void Disconnected()
    {
        _service.Disconnect();
        if (_service.Connected) _logger.LogError("Unable to disconnect.");
        StatusLabel.Foreground = Brushes.Red;
        StatusLabel.Content = "Not Connected";
    }
    
    private void OpenSettings()
    {
        var optionsMenu = App.ServiceProvider.GetRequiredService<SettingsWindow>();
        optionsMenu.ShowInTaskbar = false;
        optionsMenu.Owner = this;
        optionsMenu.ShowDialog();
    }
}