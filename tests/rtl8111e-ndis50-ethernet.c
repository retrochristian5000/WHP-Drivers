#include "ndis50_ethernet.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void ok(struct whp_ndis50_oid_result r, size_t n)
{
    assert(r.status == WHP_OID_OK && r.transferred == n && r.needed == 0);
}

static void err(struct whp_ndis50_oid_result r,
                enum whp_ndis50_oid_status status, size_t needed)
{
    assert(r.status == status && r.transferred == 0 && r.needed == needed);
}

int main(void)
{
    struct whp_ndis50_ethernet active, next, before;
    const uint8_t perm[6] = {2,1,2,3,4,5}, current[6] = {2,2,3,4,5,6};
    const uint8_t foreign[6] = {2,3,4,5,6,7};
    const uint8_t group[6] = {1,0,94,0,0,1}, other[6] = {1,0,94,0,0,2};
    const uint8_t broad[6] = {255,255,255,255,255,255};
    const uint8_t *addresses[] = {current, perm, foreign, group, other, broad};
    const uint32_t bits[] = {
        WHP_NDIS_DIRECTED, WHP_NDIS_MULTICAST, WHP_NDIS_ALL_MULTICAST,
        WHP_NDIS_BROADCAST, WHP_NDIS_PROMISCUOUS
    };
    uint8_t buf[6u*(WHP_NDIS50_MULTICAST_MAX+1u)+2u], frame[14] = {0};
    uint8_t filter[4] = {0}, multi[12];
    unsigned int mask, i, j, vectors = 0;

    assert(!whp_ndis50_ethernet_init(&active, broad, current));
    assert(!whp_ndis50_ethernet_init(&active, perm, NULL));
    assert(whp_ndis50_ethernet_init(&active, perm, current));
    memset(buf, 0x5a, sizeof(buf));
    err(whp_ndis50_ethernet_query(&active,WHP_OID_GEN_SUPPORTED_LIST,buf+1,23),
        WHP_OID_INVALID_LENGTH,24);
    assert(buf[0]==0x5a && buf[1]==0x5a && buf[24]==0x5a);
    ok(whp_ndis50_ethernet_query(&active,WHP_OID_GEN_SUPPORTED_LIST,buf+1,24),24);
    assert(buf[0]==0x5a && buf[1]==1 && buf[2]==1 && buf[3]==1 && buf[4]==0);
    assert(buf[25]==0x5a);
    ok(whp_ndis50_ethernet_query(&active,WHP_OID_802_3_PERMANENT_ADDRESS,buf,6),6);
    assert(!memcmp(buf,perm,6));
    ok(whp_ndis50_ethernet_query(&active,WHP_OID_802_3_CURRENT_ADDRESS,buf,6),6);
    assert(!memcmp(buf,current,6));
    ok(whp_ndis50_ethernet_query(&active,WHP_OID_GEN_CURRENT_PACKET_FILTER,buf,4),4);
    assert(!buf[0] && !buf[1] && !buf[2] && !buf[3]);
    ok(whp_ndis50_ethernet_query(&active,WHP_OID_802_3_MULTICAST_LIST,NULL,0),0);
    ok(whp_ndis50_ethernet_query(&active,WHP_OID_802_3_MAXIMUM_LIST_SIZE,buf,4),4);
    assert(buf[0]==WHP_NDIS50_MULTICAST_MAX && !buf[1] && !buf[2] && !buf[3]);
    err(whp_ndis50_ethernet_query(&active,0xffffffffu,buf,4),WHP_OID_NOT_SUPPORTED,0);
    err(whp_ndis50_ethernet_query(&active,WHP_OID_802_3_CURRENT_ADDRESS,NULL,6),
        WHP_OID_INVALID_DATA,0);

    memcpy(multi,group,6); memcpy(multi+6,other,6);
    ok(whp_ndis50_ethernet_prepare_set(&active,WHP_OID_802_3_MULTICAST_LIST,multi,12,&next),12);
    assert(active.multicast_count==0 && next.multicast_count==2);
    active=next;
    /* Replacing a list is not appending to the old list. */
    ok(whp_ndis50_ethernet_prepare_set(&active,WHP_OID_802_3_MULTICAST_LIST,multi,6,&next),6);
    assert(active.multicast_count==2 && next.multicast_count==1);
    active=next;
    before=next;
    err(whp_ndis50_ethernet_prepare_set(&active,WHP_OID_802_3_MULTICAST_LIST,perm,6,&next),
        WHP_OID_INVALID_DATA,0);
    err(whp_ndis50_ethernet_prepare_set(&active,WHP_OID_802_3_MULTICAST_LIST,broad,6,&next),
        WHP_OID_INVALID_DATA,0);
    err(whp_ndis50_ethernet_prepare_set(&active,WHP_OID_802_3_MULTICAST_LIST,multi,7,&next),
        WHP_OID_INVALID_LENGTH,0);
    err(whp_ndis50_ethernet_prepare_set(&active,WHP_OID_802_3_MULTICAST_LIST,buf,
        6u*(WHP_NDIS50_MULTICAST_MAX+1u),&next),WHP_OID_MULTICAST_FULL,0);
    assert(next.multicast_count==before.multicast_count &&
           !memcmp(next.multicast,before.multicast,sizeof(next.multicast)));
    err(whp_ndis50_ethernet_query(&active,WHP_OID_802_3_MULTICAST_LIST,buf,5),
        WHP_OID_INVALID_LENGTH,6);
    ok(whp_ndis50_ethernet_query(&active,WHP_OID_802_3_MULTICAST_LIST,buf,6),6);
    assert(!memcmp(buf,group,6));

    /* Every combination of the five supported filter types, against
     * own address, permanent-but-not-current, foreign, group, other,
     * broadcast. Compare the entire replacement state each time.
     */
    for (mask=0; mask<32; ++mask) {
        uint32_t f=0;
        for (i=0; i<5; ++i)
            if (mask & (1u<<i)) f |= bits[i];
        filter[0]=(uint8_t)f;
        ok(whp_ndis50_ethernet_prepare_set(&active,WHP_OID_GEN_CURRENT_PACKET_FILTER,
            filter,4,&next),4);
        assert(next.filter==f);
        active=next;
        for (j=0; j<6; ++j) {
            int expect=(f & WHP_NDIS_PROMISCUOUS) != 0;
            memcpy(frame,addresses[j],6);
            if (j==0) expect |= (f&WHP_NDIS_DIRECTED)!=0;
            if (j==3) expect |= (f&(WHP_NDIS_MULTICAST|WHP_NDIS_ALL_MULTICAST))!=0;
            if (j==4) expect |= (f&WHP_NDIS_ALL_MULTICAST)!=0;
            if (j==5) expect |= (f&WHP_NDIS_BROADCAST)!=0;
            assert(whp_ndis50_ethernet_accepts(&active,frame,sizeof(frame))==expect);
            assert(!whp_ndis50_ethernet_accepts(&active,frame,13));
            ++vectors;
        }
    }

    /* Maximum valid set and one-element-over-capacity are distinct. */
    for (i=0; i<WHP_NDIS50_MULTICAST_MAX; ++i) {
        memcpy(buf+6u*i,group,6);
        buf[6u*i+5]=(uint8_t)i;
    }
    ok(whp_ndis50_ethernet_prepare_set(&active,WHP_OID_802_3_MULTICAST_LIST,buf,
        6u*WHP_NDIS50_MULTICAST_MAX,&next),6u*WHP_NDIS50_MULTICAST_MAX);
    assert(next.multicast_count==WHP_NDIS50_MULTICAST_MAX);
    active=next;
    before=next;
    filter[0]=0x10; /* Token Ring / unsupported Ethernet filter bit. */
    err(whp_ndis50_ethernet_prepare_set(&active,WHP_OID_GEN_CURRENT_PACKET_FILTER,filter,4,&next),
        WHP_OID_NOT_SUPPORTED,0);
    err(whp_ndis50_ethernet_prepare_set(&active,WHP_OID_GEN_CURRENT_PACKET_FILTER,filter,3,&next),
        WHP_OID_INVALID_LENGTH,4);
    err(whp_ndis50_ethernet_prepare_set(&active,WHP_OID_802_3_CURRENT_ADDRESS,current,6,&next),
        WHP_OID_NOT_SUPPORTED,0);
    err(whp_ndis50_ethernet_prepare_set(&active,WHP_OID_GEN_CURRENT_PACKET_FILTER,filter,4,&active),
        WHP_OID_INVALID_DATA,0);
    assert(active.filter==before.filter && next.filter==before.filter);
    /* Clear the entire list, without changing the filter. */
    ok(whp_ndis50_ethernet_prepare_set(&active,WHP_OID_802_3_MULTICAST_LIST,NULL,0,&next),0);
    assert(next.filter==active.filter && next.multicast_count==0);
    active=next;
    filter[0]=WHP_NDIS_MULTICAST;
    ok(whp_ndis50_ethernet_prepare_set(&active,WHP_OID_GEN_CURRENT_PACKET_FILTER,filter,4,&next),4);
    memcpy(frame,group,6);
    assert(!whp_ndis50_ethernet_accepts(&next,frame,sizeof(frame)));
    printf("RTL8111E NDIS 5 Ethernet OIDs: %u filter vectors and buffer/transaction checks passed\n",vectors);
    return 0;
}
