import sys
f=sys.argv[1]; s=open(f,newline='').read(); crlf='\r\n' in s; s=s.replace('\r\n','\n')
if 'SanpOS fix: the NewTasks scan' in s: print("already patched"); sys.exit(0)
a='''    ForeachNodeSafe(&TaskResBase->trb_NewTasks, taskEntry, tmpEntry)
    {
        if (taskEntry->tle_Task == findTask)
        {
            D(bug("[TaskRes] %s: destroying new entry @ 0x%p\\n", __func__, taskEntry));
            Remove(&taskEntry->tle_Node);
            FreeMem(taskEntry, sizeof(struct TaskListEntry));
            removed = TRUE;
            break;
        }
    }

    if (!removed)
    {
#if !defined(__AROSEXEC_SMP__)
        /* Don't let any other task interfere with us at the moment */
        Forbid();
#else
        EXEC_SPINLOCK_LOCK(&TaskResBase->TaskListSpinLock, NULL, SPINLOCK_MODE_WRITE);
#endif
'''
b='''#if !defined(__AROSEXEC_SMP__)
    /* SanpOS fix: the NewTasks scan must also run under Forbid(), otherwise task_CleanList() can move
     * an entry to trb_TaskList in the middle of the scan and we free an entry that is still linked there. */
    Forbid();
#else
    EXEC_SPINLOCK_LOCK(&TaskResBase->TaskListSpinLock, NULL, SPINLOCK_MODE_WRITE);
#endif
    ForeachNodeSafe(&TaskResBase->trb_NewTasks, taskEntry, tmpEntry)
    {
        if (taskEntry->tle_Task == findTask)
        {
            D(bug("[TaskRes] %s: destroying new entry @ 0x%p\\n", __func__, taskEntry));
            Remove(&taskEntry->tle_Node);
            FreeMem(taskEntry, sizeof(struct TaskListEntry));
            removed = TRUE;
            break;
        }
    }

    if (!removed)
    {
'''
c='''        }
#if !defined(__AROSEXEC_SMP__)
        Permit();
#else
        EXEC_SPINLOCK_UNLOCK(&TaskResBase->TaskListSpinLock);
#endif
    }

    struct ETask *et'''
d='''        }
    }
#if !defined(__AROSEXEC_SMP__)
    Permit();
#else
    EXEC_SPINLOCK_UNLOCK(&TaskResBase->TaskListSpinLock);
#endif

    struct ETask *et'''
if s.count(a)!=1 or s.count(c)!=1: print("ANCHOR NOT FOUND - source differs, send me rom/task/task_execfuncs.c"); sys.exit(1)
s=s.replace(a,b).replace(c,d)
if crlf: s=s.replace('\n','\r\n')
open(f,'w',newline='').write(s); print("patched")
