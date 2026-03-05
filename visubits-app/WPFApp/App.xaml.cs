using System.IO;
using System.Reflection;
using System.Windows;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging;
using Serilog;
using Visubits.Core;
using Visubits.Service;
using Visubits.Service.Datasource;
using Visubits.WPFApp.Windows;

namespace Visubits.WPFApp;

/// <summary>
/// Interaction logic for App.xaml
/// </summary>
public partial class App : Application
{
    public static ServiceProvider ServiceProvider { get; private set; } = null!;
    
    protected override void OnStartup(StartupEventArgs e)
    {
        var location = Assembly.GetExecutingAssembly().Location;
        location = Path.GetDirectoryName(location) ?? throw new Exception("Could not get executing assembly location.");
        
        var logPath = Path.Combine(location, "logs", "log.txt");
        var configPath = Path.Combine(location, "config.json");
        
        // set up the logger configuration for this application
        Log.Logger = new LoggerConfiguration()
            .WriteTo.Console()
            .WriteTo.File(logPath, rollingInterval: RollingInterval.Day)
            .CreateLogger();

        // setup all the required services for this application
        ServiceProvider = new ServiceCollection()
            .AddSingleton<IDatasource, MicrocontrollerDatasource>()
            .AddSingleton<VisubitsService>()
            .AddSingleton<MainWindow>()
            .AddTransient<SettingsWindow>()
            .AddConfig(configPath)
            .AddLogging(configure => configure.AddSerilog())
            .BuildServiceProvider();

        ServiceProvider.GetRequiredService<MainWindow>().Show();
    }
}