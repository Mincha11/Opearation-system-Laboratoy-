
#include <linux/module.h>
#include <linux/init.h>
#include <linux/workqueue.h>
#include <linux/slab.h>
#include <linux/delay.h>
#include <linux/random.h>
#include <linux/kernel.h>
#include <linux/errno.h>

#define MAX_JOBS 5


struct lab_work {
    struct work_struct work;

    unsigned int id;
    unsigned int stages;
    unsigned int completed;
    unsigned int stage_delay_ms;
};


static struct workqueue_struct *lab_queue;


static struct lab_work jobs[MAX_JOBS];


static unsigned int job_count;


static unsigned int max_active;


static void lab_work_handler(struct work_struct *work)
{
    struct lab_work *item;
    unsigned int stage;

    
    item = container_of(work, struct lab_work, work);

    pr_info("lab4: work %u started, stages: %u\n",
            item->id, item->stages);

    
    for (stage = 0; stage < item->stages; stage++) {

        pr_info("lab4: work %u, stage %u/%u\n",
                item->id,
                stage + 1,
                item->stages);

        
        msleep(item->stage_delay_ms);

        item->completed = stage + 1;
    }

    pr_info("lab4: work %u completed (%u/%u stages)\n",
            item->id,
            item->completed,
            item->stages);
}


static int __init lab4_init(void)
{
    unsigned int i;
    unsigned int random_value;

    pr_info("lab4: module loaded\n");

    
    job_count = 3 + get_random_u32() % 3;

   
    max_active = 2 + get_random_u32() % 2;

    pr_info("lab4: jobs = %u, max_active = %u\n",
            job_count, max_active);

    
    lab_queue = alloc_workqueue(
        "lab4_queue",
        WQ_UNBOUND,
        max_active
    );

    if (!lab_queue) {
        pr_err("lab4: failed to create workqueue\n");
        return -ENOMEM;
    }

   
    for (i = 0; i < job_count; i++) {

        jobs[i].id = i + 1;

        
        random_value = get_random_u32();
        jobs[i].stages = 2 + random_value % 3;

        
        random_value = get_random_u32();
        jobs[i].stage_delay_ms = 1000 + random_value % 1000;

        jobs[i].completed = 0;

        
        INIT_WORK(&jobs[i].work, lab_work_handler);

        
        if (!queue_work(lab_queue, &jobs[i].work)) {
            pr_err("lab4: failed to queue work %u\n",
                   jobs[i].id);

            
            flush_workqueue(lab_queue);
            destroy_workqueue(lab_queue);
            lab_queue = NULL;

            return -EIO;
        }

        pr_info("lab4: work %u queued, stages = %u, delay = %u ms\n",
                jobs[i].id,
                jobs[i].stages,
                jobs[i].stage_delay_ms);
    }

    pr_info("lab4: all works queued, init finished\n");

    return 0;
}


static void __exit lab4_exit(void)
{
    unsigned int i;

    pr_info("lab4: module unloading, waiting for works\n");

    
    flush_workqueue(lab_queue);

   
    destroy_workqueue(lab_queue);
    lab_queue = NULL;

    
    for (i = 0; i < job_count; i++) {

        if (jobs[i].completed == jobs[i].stages) {
            pr_info("lab4: work %u finished successfully\n",
                    jobs[i].id);
        } else {
            pr_info("lab4: work %u was not completed (%u/%u)\n",
                    jobs[i].id,
                    jobs[i].completed,
                    jobs[i].stages);
        }
    }

    pr_info("lab4: all works finished, workqueue destroyed\n");
    pr_info("lab4: module unloaded\n");
}

module_init(lab4_init);
module_exit(lab4_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Linux workqueue long jobs lab");

