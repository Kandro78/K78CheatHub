using TrainerModule;
using Xunit;

public class LifecycleTests
{
    [Fact]
    public void Lifecycle_CampaignStartedAfterConnect_AppliesOnce()
    {
        object current = null;
        int applied = 0;
        var life = new Lifecycle(() => applied++, m => { }, dt => { }, () => current);

        life.OnConnect(); // main menu: no campaign yet
        Assert.Equal(0, applied);

        current = new object();
        life.CampaignLoaded();
        life.CampaignLoaded();
        life.OnConnect();
        Assert.Equal(1, applied);

        current = new object(); // another save loaded
        life.CampaignLoaded();
        Assert.Equal(2, applied);
    }

    [Fact]
    public void Lifecycle_AttachedMidBattle_AppliesMissionOnce()
    {
        object mission = new object();
        int missions = 0;
        var life = new Lifecycle(() => { }, _ => missions++, _ => { }, () => null, () => mission);

        life.OnConnect();
        life.OnConnect();
        Assert.Equal(1, missions);

        mission = new object();
        life.OnConnect();
        Assert.Equal(2, missions);
    }
}
