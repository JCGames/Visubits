using System.IO;
using System.Text.Json;
using Microsoft.Extensions.Logging;

namespace Visubits.Core;

/// <summary>
/// Manages the configuration file for Visubits.
/// </summary>
public class Config
{
    private ILogger<Config>? _logger;
    private string? _filePath;

    /// <summary>
    /// The sample rate of the microcontroller.
    /// </summary>
    public uint SampleRate { get; set; } = 1000000;
    
    /// <summary>
    /// The number of samples the microcontroller should acquire.
    /// </summary>
    public ushort Samples { get; set; } = 1024;
    
    /// <summary>
    /// Determines whether the splice line should be shown or not.
    /// </summary>
    public bool ShowSpliceLine { get; set; }
    
    public Config() { }

    /// <summary>
    /// Loads the application's configuration file from the desginated file path.
    /// </summary>
    /// <param name="filePath"></param>
    /// <param name="logger"></param>
    /// <returns></returns>
    public static Config Load(string filePath, ILogger<Config> logger)
    {
        try
        {
            Config config;
            
            if (File.Exists(filePath) && JsonSerializer.Deserialize<Config>(File.ReadAllText(filePath)) is { } result)
            {
                config = result;
            }
            else
            {
                config = new Config();
            }
            
            config._logger = logger;
            config._filePath = filePath;
            return config;
        }
        catch (Exception ex)
        {
            logger.LogError("Unable to load config: {Exception}", ex);
            throw;
        }
    }

    /// <summary>
    /// Saves all the changed properties to the configuration's file path.
    /// </summary>
    public void Save()
    {
        try
        {
            ArgumentNullException.ThrowIfNull(_filePath);
            File.WriteAllText(_filePath, JsonSerializer.Serialize(this, new JsonSerializerOptions { WriteIndented = true }));
        }
        catch (Exception ex)
        {
            _logger?.LogError("Unable to save config: {Exception}", ex);
        }
    }
}