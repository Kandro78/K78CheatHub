using TrainerApp;
using Xunit;

public class UpdateCheckTests
{
    [Theory]
    [InlineData("v1.0.5", "1.0.4", true)]
    [InlineData("v1.1.0", "1.0.9", true)]
    [InlineData("v1.0.10", "1.0.9", true)] // numeric, not text order
    [InlineData("v1.0.4", "1.0.4", false)]
    [InlineData("v1.0.3", "1.0.4", false)]
    [InlineData("nightly", "1.0.4", false)]
    [InlineData(null, "1.0.4", false)]
    [InlineData("v1.0.5", "", false)]
    public void IsNewer(string? tag, string current, bool expected) => Assert.Equal(expected, UpdateCheck.IsNewer(tag, current));
}
