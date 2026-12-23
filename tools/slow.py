"""Count five-second windows inside continuous play where the game updated less than once per field.
A low window counts only when the windows right before and after it are full, so scene starts and ends are left out."""
import re,sys
w=[(int(a),int(b),int(c)) for a,b,c in re.findall(r"^\[rate\] fields (\d+)-(\d+): (\d+) game",open(sys.argv[1],errors="replace").read(),re.M)]
full=lambda x:x[2]>=x[1]-x[0]-1
bad=[w[i] for i in range(1,len(w)-1) if not full(w[i]) and full(w[i-1]) and full(w[i+1]) and w[i-1][1]==w[i][0] and w[i][1]==w[i+1][0]]
print(len(bad),"of",sum(map(full,w))+len(bad),bad or "")
