# How to calibrate the level

Calibrate LEVEL once. It keeps the calibration across a restart.

## Zero it with a reversal

*Reversal zero* removes the stick's own zero error. The level then reads to
about 0.1°.

1. Open LEVEL and press A and B together.
2. Choose *Reversal zero*.
3. Place the stick on any flat surface. The surface need not be level.
4. Press A and leave the stick alone while it averages.
5. Turn the stick 180° on the same spot, on the same face.

   ![The second pose of Reversal zero, ready for A](../../site/screens/level-reversal.svg)

6. Press A again.

If the screen shows `DISTURBED`, press A to repeat the pose.

## Remove bias and scale error

*Flip axis calibration* also removes the accelerometer's bias and scale error.
It takes six poses.

1. Open LEVEL and press A and B together.
2. Choose *Flip axis calibration*.
3. Hold the stick in the pose the screen names and press A.
4. Repeat for each pose: top edge up and down, left end up and down, screen up
   and down.

The screen shows `not in that orientation yet` until the pose is right.

## Undo a calibration

Choose *Clear calibration* in the same menu to return to the factory readings.

The [LEVEL reference](../reference/apps/level.md) lists the other menu rows.
