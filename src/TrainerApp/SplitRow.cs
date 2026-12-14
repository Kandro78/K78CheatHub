using System.Windows;
using System.Windows.Controls;

namespace TrainerApp;

// Two children on one line, the second at the right edge; when both don't fit, the second goes below the first.
public sealed class SplitRow : Panel
{
    const double Gap = 8;
    bool split;

    protected override Size MeasureOverride(Size available)
    {
        var (a, b) = (InternalChildren[0], InternalChildren[1]);
        a.Measure(new Size(double.PositiveInfinity, double.PositiveInfinity));
        b.Measure(available);
        var (x, y) = (a.DesiredSize, b.DesiredSize);
        split = x.Width + y.Width > available.Width;
        if (!split) return new Size(x.Width + y.Width, Math.Max(x.Height, y.Height));
        a.Measure(available); // a long text wraps
        return new Size(Math.Max(a.DesiredSize.Width, y.Width), a.DesiredSize.Height + Gap + y.Height);
    }

    protected override Size ArrangeOverride(Size size)
    {
        var (a, b) = (InternalChildren[0], InternalChildren[1]);
        double w = Math.Min(b.DesiredSize.Width, size.Width), first = a.DesiredSize.Height;
        a.Arrange(split ? new Rect(0, 0, size.Width, first) : new Rect(0, 0, size.Width - w, size.Height));
        b.Arrange(split ? new Rect(0, first + Gap, w, b.DesiredSize.Height) : new Rect(size.Width - w, 0, w, size.Height));
        return size;
    }
}
