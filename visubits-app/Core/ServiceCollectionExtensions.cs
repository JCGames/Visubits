using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Logging;

namespace Visubits.Core;

public static class ServiceCollectionExtensions
{
    /// <summary>
    /// Adds a <see cref="Config"/> singleton to the service collection.
    /// </summary>
    /// <param name="services"></param>
    /// <param name="filePath"></param>
    /// <returns></returns>
    public static IServiceCollection AddConfig(this IServiceCollection services, string filePath)
    {
        services.AddSingleton(sp => Config.Load(filePath, (ILogger<Config>)sp.GetRequiredService(typeof(ILogger<Config>))));
        return services;
    }
}