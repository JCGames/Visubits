namespace Visubits.Core;

/// <summary>
/// Describes a single sample sent from the microcontroller.
/// </summary>
public class Sample
{
    public ushort Bits { get; set; }
    public ulong Timestamp { get; set; }
}