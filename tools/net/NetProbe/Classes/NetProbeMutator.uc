class NetProbeMutator extends Mutator;

function PostBeginPlay()
{
	Super.PostBeginPlay();
	Spawn(class'NetProbeChild',,, vect(10,20,30));
}
