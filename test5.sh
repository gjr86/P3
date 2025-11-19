cat < missing.txt
or echo "input redirection failed, so this should run"

echo success > ok.txt
and echo "previous succeeded, so this should run" >> ok.txt

cat ok.txt
echo faliure > ok.txt #This comment should not cause issues, but we are resetting the example cat file

exit
