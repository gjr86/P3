false
or echo "previous failed → this runs"

true
and echo "previous succeeded → this runs"

true
or echo "this should NOT run"

false
and echo "this should NOT run"

exit
echo "this should never print"