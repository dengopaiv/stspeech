/*
 * version.h - the project's version, in one place.
 *
 * This is the single source of truth.  CMake parses ST_VERSION out of this
 * file for its own project version, and the release workflow reads the same
 * define to decide what to tag the commit with - so editing this line is what
 * cuts a release.
 *
 * Pushing to main without touching it republishes the same tag: the tag moves
 * to the new commit and the binaries on the release are replaced.  Bump it to
 * start a new release instead.
 *
 * Keep it to MAJOR.MINOR.PATCH; the workflow rejects anything else rather
 * than tagging something unusable.
 */

#ifndef ST_VERSION_H
#define ST_VERSION_H

#define ST_VERSION "1.0.0"

#endif /* ST_VERSION_H */
