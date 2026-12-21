class NetProbeChild extends NetProbeActor;

var byte CByte;

replication
{
	reliable if (Role == ROLE_Authority)
		CByte;
}

function Timer()
{
	Super.Timer();
	if (Step % 14 == 0)
		CByte = Step & 255;
}
