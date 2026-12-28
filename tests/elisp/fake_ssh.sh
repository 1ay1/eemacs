#!/bin/sh
# ssh, as eemacs-remote.el uses it, without a server: a login (-M) asks for a
# password and stays; anything else runs its last argument here.
for a in "$@"; do [ "$a" = -M ] && master=1; [ "$a" = BatchMode=yes ] && batch=1; last=$a; done
[ -n "$master" ] || exec sh -c "$last"
if [ -z "$batch" ]; then   # (one made again by itself: the agent has the key by then)
  while :; do
    printf "%s's password: " "$last"
    read -r word || exit 255
    [ "$word" = sesame ] && break
    printf "\r\nPermission denied, please try again.\r\n"
  done
fi
echo eemacs-is-in
exec sleep 600
