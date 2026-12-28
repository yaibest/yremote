#!/bin/bash
# The files the takes show: demo-files.sh <disk> <en|zh>: a studio's project there, this laptop's folder here.
set -eu
D=$1; L=$2
mkdir -p "$D/Projects/Harbor"/{Footage,Renders,Sound,Scripts} "$D/home/Downloads" "$D/Laptop/Deliverables" "$D/Laptop/Reference"
f() { mkfile -n "$2" "$D/$1"; touch -t "$3" "$D/$1"; }
head -c 281000000 /dev/urandom > "$D/Projects/Harbor/harbor-final.mp4"; touch -t 202612271840 "$D/Projects/Harbor/harbor-final.mp4"   # (sent for real: nothing to squeeze)
f "Projects/Harbor/harbor-poster.png" 6200k 202612271612
f "Projects/Harbor/color-notes.pdf" 840k 202612261105
f "Projects/Harbor/shot-list.xlsx" 96k 202612241730
f "Projects/Harbor/Renders/shot-014.exr" 24m 202612280911
f "Projects/Harbor/Renders/shot-013.exr" 24m 202612280852
for n in 006 007 008 009 010 011 012 015 016 017; do f "Projects/Harbor/Renders/shot-$n.exr" 24m 202612280840; done
f "Laptop/brief.pdf" 1240k 202612221020
f "Laptop/storyboard.key" 18m 202612231544
f "Laptop/logo.svg" 12k 202612201330
for d in Footage Renders Sound Scripts; do touch -t 202612270930 "$D/Projects/Harbor/$d"; done
cat > "$D/Projects/Harbor/Scripts/render.sh" <<'R'
#!/bin/zsh
# what the terminal's scene runs: made-up progress
print "\e[1mharbor\e[0m  12 shots, 1920x1080, 60 fps\n"
n=0; bar="#####"; [ "$(tput cols)" -ge 70 ] || bar="##"   # (a phone's lines are short)
for s in 006 007 008 009 010 011 012 013 014 015 016 017; do
  printf "  \e[90mshot %s\e[0m  \e[38;5;75m" $s
  for i in {1..8}; do printf "$bar"; sleep .012; done
  printf "\e[0m  \e[32mdone\e[0m  \e[90m%d frames\e[0m\n" $((96 + (n++ * 37) % 140))
done
print "\n\e[1m12 shots rendered\e[0m, 0 errors"
R
chmod +x "$D/Projects/Harbor/Scripts/render.sh"
cat > "$D/home/.zshrc" <<'R'
PROMPT=$'%F{75}studio%f %F{245}%1~%f %F{114}>%f '
unsetopt PROMPT_SP; HISTFILE=; cd /Volumes/Studio/Projects/Harbor; clear
R
