using System.Globalization;
using System.Text.RegularExpressions;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;

namespace Visubits.WPFApp.Components;

/// <summary>
/// Describes a text box that only excepts number values.
/// </summary>
public partial class NumberTextBox : TextBox
{
    public double Default { get; set; } = 0;
    public double MaxNumber { get; set; } = double.MaxValue;
    public double MinNumber { get; set; } = double.MinValue;
    public event Action<double>? NumberChanged;
    
    /// <summary>
    /// Sets the value of the numbers text box.
    /// </summary>
    /// <param name="value"></param>
    public void SetValue(double value)
    {
        if (value > MaxNumber)
        {
            Text = MaxNumber.ToString("N2", CultureInfo.InvariantCulture);
        }
        else if (value < MinNumber)
        {
            Text = MinNumber.ToString("N2", CultureInfo.InvariantCulture);
        }
        else
        {
            Text = value.ToString("N2", CultureInfo.InvariantCulture);
        }
    }
    
    private static bool IsNumber(string text) => NumberRegex().IsMatch(text);
    
    protected override void OnPreviewTextInput(TextCompositionEventArgs e) => e.Handled = !IsNumber(e.Text);

    protected override void OnPreviewKeyDown(KeyEventArgs e)
    {
        switch (e.Key)
        {
            case Key.Space:
                e.Handled = true;
                break;
            case Key.Enter:
            {
                OnNumberChanged();
                e.Handled = true;
                break;
            }
        }
    }

    protected override void OnLostFocus(RoutedEventArgs e) => OnNumberChanged();

    protected virtual void OnNumberChanged()
    {
        if (double.TryParse(Text, out var value))
        {
            if (value > MaxNumber)
            {
                value = MaxNumber;
                Text = MaxNumber.ToString("N2", CultureInfo.InvariantCulture);
            }
            else if (value < MinNumber)
            {
                value = MinNumber;
                Text = MinNumber.ToString("N2", CultureInfo.InvariantCulture);
            }
                
            NumberChanged?.Invoke(value);
        }
        else
        {
            value = Default;
            Text = Default.ToString("N2", CultureInfo.InvariantCulture);
                
            NumberChanged?.Invoke(value);
        }
    }

    [GeneratedRegex(@"[0-9\.]+")]
    private static partial Regex NumberRegex();
}