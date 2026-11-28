#!/bin/sh
# Leaves a background child behind; it is re-parented to PID 1, which must reap it.
sleep 1 &
