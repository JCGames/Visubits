using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using Microsoft.Extensions.Logging;
using Visubits.Core;
using Visubits.Service.Datasource;

namespace Visubits.WPFApp.Windows;

public partial class SettingsWindow : Window
{
    private readonly IDatasource _datasource;
    private readonly Config _config;
    private readonly ILogger<SettingsWindow> _logger;
    private readonly bool _hasBeenInitialized;

    private uint sampleRate;
    private ushort samples;
    private bool showSpliceLine;
    
    private readonly Dictionary<ushort, int> _sampleRateToIndex = new()
    {
        { 1024, 0 },
        { 2048, 1 },
        { 4092, 2 },
    };
    
    public SettingsWindow(IDatasource datasource, Config config, ILogger<SettingsWindow> logger)
    {
        InitializeComponent();
        
        _datasource = datasource;
        _config = config;
        _logger = logger;
        
        SamplesComboBox.Items.Clear();

        foreach (var item in _sampleRateToIndex)
        {
            SamplesComboBox.Items.Add(new ListBoxItem { Content = item.Key.ToString() });
        }
        
        // load settings from config
        sampleRate = _config.SampleRate;
        samples = _config.Samples;
        showSpliceLine = _config.ShowSpliceLine;
        
        SampleRateTextBox.Text = sampleRate.ToString();
        SamplesComboBox.SelectedIndex = _sampleRateToIndex[samples];
        SpliceLineCheckBox.IsChecked = showSpliceLine;
        
        _hasBeenInitialized = true;
    }

    protected override void OnKeyDown(KeyEventArgs e)
    {
        if (e.Key == Key.Escape)
        {
            Close();
            e.Handled = true;
        }
        else if (e.Key == Key.Enter)
        {
            Save();
            e.Handled = true;
        }
        else if ((Keyboard.Modifiers & ModifierKeys.Control) != 0)
        {
            if (e.Key == Key.O)
            {
                Close();
                e.Handled = true;
            }
        }
    }

    private void SaveButton_Click(object sender, RoutedEventArgs e)
    {
        Save();
    }

    private void SampleRateTextBox_OnTextChanged(object sender, TextChangedEventArgs e)
    {
        // don't run until our constructor has finished
        // for some weird reason it seems that these events
        // run before the constructor at times, it's kinda annoying
        if (!_hasBeenInitialized) return;
        
        if (uint.TryParse(SampleRateTextBox.Text, out var sr))
        {
            sampleRate = sr;
        }
    }

    private void SamplesListBox_OnSelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        // don't run until our constructor has finished
        // for some weird reason it seems that these events
        // run before the constructor at times, it's kinda annoying
        if (!_hasBeenInitialized) return;
        samples = _sampleRateToIndex.First(x => x.Value == SamplesComboBox.SelectedIndex).Key;
    }

    private void SpliceLineCheckBox_OnClick(object sender, RoutedEventArgs e)
    {
        if (!_hasBeenInitialized) return;
        showSpliceLine = SpliceLineCheckBox.IsChecked ?? false;
    }

    private void Save()
    {
        // don't run until our constructor has finished
        // for some weird reason it seems that these events
        // run before the constructor at times, it's kinda annoying
        if (!_hasBeenInitialized) return; 
        
        // ensure configuration is within restrictions
        if (sampleRate is < Constants.MinSampleRate or > Constants.MaxSampleRate)
        {
            MessageBox.Show(this, "Invalid sample rate entered.", "Oof!");
            sampleRate = Math.Clamp(sampleRate, Constants.MinSampleRate, Constants.MaxSampleRate);
            SampleRateTextBox.Text = sampleRate.ToString();
            return;
        }
        
        var normal = Cursor;
        Cursor = Cursors.Wait;
        
        // save the new configuration to our config file
        _config.SampleRate = sampleRate;
        _config.Samples = samples;
        _config.ShowSpliceLine = showSpliceLine;
        _config.Save();

        // update the microcontroller
        _datasource.ChangeSampleRate(_config.SampleRate);
        _datasource.ChangeSamples(_config.Samples);
        _datasource.UpdateConfiguration();
        
        // update the timeline based on the configuration
        Timeline.GlobalTimeSpan = _config.Samples;
        Timeline.CenterCamera();
     
        _logger.LogInformation("Saved settings.");

        Cursor = normal;
        Close();
    }
}