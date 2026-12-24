%nprocshared=8
%Mem=6GB
%Chk=g16.chk
#P rB3LYP/6-31G* 6D 10F Opt=()  Freq=() GFInput  Punch=(MO)
empiricaldispersion=GD3BJ Pop=(NBO,full) 

ethene-nbo

0 1 ! charge and multiplicity
 C     -0.0185240900     0.0000000000     0.0000000000
 C     1.3585240900     0.0000000000     0.0000000000
 H     -0.5306713700     0.0000000000     0.9851013000
 H     -0.5306713700     0.0000000000     -0.9851013000
 H     1.8706713700     0.0000000000     -0.9851013000
 H     1.8706713700     0.0000000000     0.9851013000

