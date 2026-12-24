%nprocshared=8
%Mem=6GB
%Chk=g16.chk
#P rB3LYP/6-31G* 6D 10F Opt=()  Freq=() GFInput  Punch=(MO)
empiricaldispersion=GD3BJ Pop=(NBO,full) 

hbond-acceptor

0 1 ! charge and multiplicity
 O     -0.0133163900     0.0000000000     -0.0188318000
 H     0.9760108200     0.0000000000     0.0240161300
 H     -0.3026745400     0.0000000000     0.9282036500

