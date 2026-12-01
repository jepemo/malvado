# Observers and scoped cleanup

Status: future proposal.

Some games need a process to react when a resource or shared value changes.
Possible approaches include existing process mailboxes, explicit polling, or
observer subscriptions with scoped cleanup. Mailboxes fit process messaging;
observers can avoid repeated polling but create lifetime and re-entrancy risks.

Provisional use case: a HUD observes a health value and unsubscribes when it
dies. No subscription API is selected. Define owner scope, cancellation,
notification ordering, mutation during callbacks, cross-thread access, and
behavior after publisher destruction. Prefer existing ownership and mailbox
patterns unless a measured use case justifies another mechanism. Test teardown,
dead subscribers, and nested notifications.
